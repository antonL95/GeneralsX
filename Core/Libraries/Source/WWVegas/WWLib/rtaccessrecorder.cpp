#include "rtaccessrecorder.h"

#ifdef RTS_RT_ACCESS_RECORDER

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#if defined(__linux__) || defined(__APPLE__)
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace
{

constexpr size_t kTableCapacity = 1u << 18;
constexpr size_t kTableMask = kTableCapacity - 1;
constexpr size_t kMaxGuardRegions = 32;
constexpr size_t kFaultRingCapacity = 1u << 14;
constexpr size_t kFaultRingMask = kFaultRingCapacity - 1;

struct Entry
{
	const char* field;
	const char* file;
	uint32_t line;
	uint8_t phase;
	uint8_t isWrite;
	uintptr_t callerPc;
	std::atomic<uint8_t> occupied;
};

struct GuardRegion
{
	const char* name;
	uintptr_t base;
	size_t size;
	size_t allocSize;
	bool active;
};

struct FaultEvent
{
	uint32_t regionIndex;
	uint32_t offset;
	uint8_t phase;
	uintptr_t pc;
};

Entry g_table[kTableCapacity];
std::atomic<uint8_t> g_phase{static_cast<uint8_t>(RTAccessPhase::None)};
std::atomic<bool> g_initialized{false};
std::atomic<bool> g_enabled{false};
std::atomic<bool> g_guardEnabled{false};
std::atomic<bool> g_dumped{false};
std::mutex g_guardMutex;
GuardRegion g_guards[kMaxGuardRegions];
size_t g_guardCount = 0;
size_t g_pageSize = 4096;
FaultEvent g_faultRing[kFaultRingCapacity];
std::atomic<uint32_t> g_faultHead{0};
std::atomic<uint32_t> g_faultTail{0};
std::string g_outPath;

#if defined(__linux__) || defined(__APPLE__)
struct sigaction g_prevSegvAction{};
bool g_segvInstalled = false;
#endif

const char* phaseName(RTAccessPhase phase)
{
	switch (phase)
	{
	case RTAccessPhase::LogicUpdate: return "logic_update";
	case RTAccessPhase::ClientUpdate: return "client_update";
	case RTAccessPhase::Prepare: return "prepare";
	case RTAccessPhase::Draw: return "draw";
	case RTAccessPhase::PostDraw: return "post_draw";
	default: return "none";
	}
}

uint64_t hashKey(const char* field, const char* file, uint32_t line, uint8_t phase, uint8_t isWrite, uintptr_t callerPc)
{
	uint64_t h = 14695981039346656037ull;
	auto mix = [&](uint64_t v)
	{
		h ^= v;
		h *= 1099511628211ull;
	};
	mix(reinterpret_cast<uintptr_t>(field));
	mix(reinterpret_cast<uintptr_t>(file));
	mix(line);
	mix(phase);
	mix(isWrite);
	mix(callerPc);
	return h;
}

void insertEntry(const char* field, const char* file, uint32_t line, uint8_t phase, uint8_t isWrite, uintptr_t callerPc)
{
	if (phase == static_cast<uint8_t>(RTAccessPhase::None))
		return;
	const uint64_t h = hashKey(field, file, line, phase, isWrite, callerPc);
	size_t idx = static_cast<size_t>(h) & kTableMask;
	for (size_t probe = 0; probe < 128; ++probe)
	{
		Entry& slot = g_table[idx];
		uint8_t state = slot.occupied.load(std::memory_order_acquire);
		if (state == 2)
		{
			if (slot.field == field && slot.file == file && slot.line == line &&
				slot.phase == phase && slot.isWrite == isWrite && slot.callerPc == callerPc)
			{
				return;
			}
		}
		else if (state == 0)
		{
			uint8_t expected = 0;
			if (slot.occupied.compare_exchange_strong(expected, 1, std::memory_order_acq_rel))
			{
				slot.field = field;
				slot.file = file;
				slot.line = line;
				slot.phase = phase;
				slot.isWrite = isWrite;
				slot.callerPc = callerPc;
				slot.occupied.store(2, std::memory_order_release);
				return;
			}
			continue;
		}
		idx = (idx + 1) & kTableMask;
	}
}

#if defined(__linux__) || defined(__APPLE__)
void segvHandler(int sig, siginfo_t* info, void* uctx)
{
	const uintptr_t addr = reinterpret_cast<uintptr_t>(info->si_addr);
	for (size_t i = 0; i < g_guardCount; ++i)
	{
		const GuardRegion& r = g_guards[i];
		if (!r.active)
			continue;
		if (addr >= r.base && addr < r.base + r.allocSize)
		{
			const uintptr_t page = addr & ~(static_cast<uintptr_t>(g_pageSize) - 1u);
			mprotect(reinterpret_cast<void*>(page), g_pageSize, PROT_READ | PROT_WRITE);
			uintptr_t pc = 0;
#if defined(__linux__) && defined(__aarch64__)
			pc = static_cast<uintptr_t>(reinterpret_cast<ucontext_t*>(uctx)->uc_mcontext.pc);
#elif defined(__linux__) && defined(__x86_64__)
			pc = static_cast<uintptr_t>(reinterpret_cast<ucontext_t*>(uctx)->uc_mcontext.gregs[REG_RIP]);
#else
			(void)uctx;
#endif
			const uint32_t head = g_faultHead.fetch_add(1, std::memory_order_relaxed);
			FaultEvent& ev = g_faultRing[head & kFaultRingMask];
			ev.regionIndex = static_cast<uint32_t>(i);
			ev.offset = static_cast<uint32_t>(addr - r.base);
			ev.phase = g_phase.load(std::memory_order_relaxed);
			ev.pc = pc;
			return;
		}
	}
	if (g_prevSegvAction.sa_flags & SA_SIGINFO)
	{
		if (g_prevSegvAction.sa_sigaction)
			g_prevSegvAction.sa_sigaction(sig, info, uctx);
	}
	else if (g_prevSegvAction.sa_handler != SIG_DFL && g_prevSegvAction.sa_handler != SIG_IGN)
	{
		g_prevSegvAction.sa_handler(sig);
	}
	else
	{
		signal(sig, SIG_DFL);
		raise(sig);
	}
}

void setGuardsProtection(int prot)
{
	if (!g_guardEnabled.load(std::memory_order_relaxed))
		return;
	for (size_t i = 0; i < g_guardCount; ++i)
	{
		const GuardRegion& r = g_guards[i];
		if (r.active && r.base != 0 && r.allocSize != 0)
			mprotect(reinterpret_cast<void*>(r.base), r.allocSize, prot);
	}
}
#endif

void ensureInitialized()
{
	if (g_initialized.load(std::memory_order_acquire))
		return;
	static std::mutex initMutex;
	std::lock_guard<std::mutex> lock(initMutex);
	if (g_initialized.load(std::memory_order_relaxed))
		return;
#if defined(__linux__) || defined(__APPLE__)
	const long ps = sysconf(_SC_PAGESIZE);
	if (ps > 0)
		g_pageSize = static_cast<size_t>(ps);
#endif
	const char* outEnv = std::getenv("GENERALSX_RT_ACCESS_OUT");
	if (outEnv && *outEnv)
	{
		g_outPath = outEnv;
		g_enabled.store(true, std::memory_order_release);
		const char* guardEnv = std::getenv("GENERALSX_RT_ACCESS_GUARD");
		if (!guardEnv || std::strcmp(guardEnv, "0") != 0)
		{
#if defined(__linux__)
			struct sigaction sa{};
			sa.sa_sigaction = segvHandler;
			sa.sa_flags = SA_SIGINFO | SA_RESTART;
			sigemptyset(&sa.sa_mask);
			if (sigaction(SIGSEGV, &sa, &g_prevSegvAction) == 0)
			{
				g_segvInstalled = true;
				g_guardEnabled.store(true, std::memory_order_release);
			}
#endif
		}
		std::atexit(RTAccessRecorder::dump);
	}
	g_initialized.store(true, std::memory_order_release);
}

std::string normalizePath(const char* raw)
{
	if (!raw)
		return "?";
	std::string s(raw);
	const char* markers[] = {
		"/Core/",
		"/GeneralsMD/",
		"/Generals/"
	};
	for (const char* marker : markers)
	{
		const size_t pos = s.find(marker);
		if (pos != std::string::npos)
			return s.substr(pos + 1);
	}
	return s;
}

std::unordered_map<uintptr_t, std::string> resolvePcs(const std::set<uintptr_t>& pcs)
{
	std::unordered_map<uintptr_t, std::string> out;
	if (pcs.empty())
		return out;
#if defined(__linux__)
	std::vector<uintptr_t> pcList(pcs.begin(), pcs.end());
	const size_t batchSize = 128;
	for (size_t start = 0; start < pcList.size(); start += batchSize)
	{
		const size_t end = std::min(start + batchSize, pcList.size());
		std::string cmd = "addr2line -e /proc/self/exe -s";
		for (size_t i = start; i < end; ++i)
		{
			char buf[32];
			std::snprintf(buf, sizeof(buf), " 0x%lx", static_cast<unsigned long>(pcList[i]));
			cmd += buf;
		}
		FILE* pipe = popen(cmd.c_str(), "r");
		if (!pipe)
			break;
		char line[512];
		for (size_t i = start; i < end; ++i)
		{
			if (!std::fgets(line, sizeof(line), pipe))
				break;
			size_t len = std::strlen(line);
			while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
				line[--len] = '\0';
			std::string resolved(line);
			if (resolved.find("??") == std::string::npos && !resolved.empty())
			{
				const size_t disc = resolved.find(" (discriminator");
				if (disc != std::string::npos)
					resolved.resize(disc);
				out[pcList[i]] = resolved;
			}
		}
		pclose(pipe);
	}
#endif
	for (uintptr_t pc : pcs)
	{
		if (out.find(pc) != out.end())
			continue;
#if defined(__linux__) || defined(__APPLE__)
		Dl_info info{};
		if (dladdr(reinterpret_cast<void*>(pc), &info) && info.dli_sname)
		{
			char buf[256];
			const uintptr_t diff = pc - reinterpret_cast<uintptr_t>(info.dli_saddr);
			std::snprintf(buf, sizeof(buf), "%s+0x%lx", info.dli_sname, static_cast<unsigned long>(diff));
			out[pc] = buf;
			continue;
		}
#endif
		char buf[32];
		std::snprintf(buf, sizeof(buf), "0x%lx", static_cast<unsigned long>(pc));
		out[pc] = buf;
	}
	return out;
}

std::string joinPhaseSites(const std::map<RTAccessPhase, std::set<std::string>>& byPhase)
{
	if (byPhase.empty())
		return "-";
	std::string result;
	bool firstPhase = true;
	for (const auto& [phase, sites] : byPhase)
	{
		if (!firstPhase)
			result += "; ";
		firstPhase = false;
		result += phaseName(phase);
		result += "(";
		bool firstSite = true;
		size_t shown = 0;
		for (const auto& site : sites)
		{
			if (shown >= 8)
			{
				result += ", +" + std::to_string(sites.size() - shown) + " more";
				break;
			}
			if (!firstSite)
				result += ", ";
			firstSite = false;
			result += site;
			++shown;
		}
		result += ")";
	}
	return result;
}

}

RTAccessRecorder::PhaseScope::PhaseScope(RTAccessPhase phase)
	: m_previous(RTAccessRecorder::setPhase(phase))
{
}

RTAccessRecorder::PhaseScope::~PhaseScope()
{
	RTAccessRecorder::setPhase(m_previous);
}

bool RTAccessRecorder::enabled()
{
	ensureInitialized();
	return g_enabled.load(std::memory_order_relaxed);
}

RTAccessPhase RTAccessRecorder::currentPhase()
{
	return static_cast<RTAccessPhase>(g_phase.load(std::memory_order_relaxed));
}

RTAccessPhase RTAccessRecorder::setPhase(RTAccessPhase phase)
{
	ensureInitialized();
	const RTAccessPhase prev = static_cast<RTAccessPhase>(g_phase.exchange(static_cast<uint8_t>(phase), std::memory_order_acq_rel));
#if defined(__linux__) || defined(__APPLE__)
	if (g_guardEnabled.load(std::memory_order_relaxed))
	{
		if (phase == RTAccessPhase::LogicUpdate || phase == RTAccessPhase::Draw || phase == RTAccessPhase::PostDraw)
			setGuardsProtection(PROT_READ);
		else
			setGuardsProtection(PROT_READ | PROT_WRITE);
	}
#endif
	return prev;
}

void RTAccessRecorder::recordRead(const char* field, const char* file, uint32_t line, uintptr_t callerPc)
{
	if (!g_enabled.load(std::memory_order_relaxed))
		return;
	const uint8_t phase = g_phase.load(std::memory_order_relaxed);
	if (phase == static_cast<uint8_t>(RTAccessPhase::None))
		return;
	insertEntry(field, file, line, phase, 0, callerPc);
}

void RTAccessRecorder::recordWrite(const char* field, const char* file, uint32_t line, uintptr_t callerPc)
{
	if (!g_enabled.load(std::memory_order_relaxed))
		return;
	const uint8_t phase = g_phase.load(std::memory_order_relaxed);
	if (phase == static_cast<uint8_t>(RTAccessPhase::None))
		return;
	insertEntry(field, file, line, phase, 1, callerPc);
}

void RTAccessRecorder::recordReadLoc(const char* field, const std::source_location& loc)
{
	if (!g_enabled.load(std::memory_order_relaxed))
		return;
	const uint8_t phase = g_phase.load(std::memory_order_relaxed);
	if (phase == static_cast<uint8_t>(RTAccessPhase::None))
		return;
	insertEntry(field, loc.file_name(), loc.line(), phase, 0, 0);
}

void RTAccessRecorder::recordWriteLoc(const char* field, const std::source_location& loc)
{
	if (!g_enabled.load(std::memory_order_relaxed))
		return;
	const uint8_t phase = g_phase.load(std::memory_order_relaxed);
	if (phase == static_cast<uint8_t>(RTAccessPhase::None))
		return;
	insertEntry(field, loc.file_name(), loc.line(), phase, 1, 0);
}

void* RTAccessRecorder::allocGuarded(size_t size)
{
	ensureInitialized();
	const size_t ps = g_pageSize > 0 ? g_pageSize : 4096;
	const size_t allocSize = ((size + ps - 1) / ps) * ps;
	void* ptr = nullptr;
#if defined(__linux__) || defined(__APPLE__)
	if (posix_memalign(&ptr, ps, allocSize) != 0)
		return nullptr;
#else
	ptr = std::malloc(allocSize);
#endif
	return ptr;
}

void RTAccessRecorder::freeGuarded(void* ptr)
{
	if (!ptr)
		return;
	unregisterGuardRegion(ptr);
	std::free(ptr);
}

void RTAccessRecorder::registerGuardRegion(const char* name, void* base, size_t size)
{
	ensureInitialized();
	if (!base || size == 0)
		return;
	std::lock_guard<std::mutex> lock(g_guardMutex);
	const size_t ps = g_pageSize > 0 ? g_pageSize : 4096;
	const size_t allocSize = ((size + ps - 1) / ps) * ps;
	for (size_t i = 0; i < g_guardCount; ++i)
	{
		if (g_guards[i].base == reinterpret_cast<uintptr_t>(base))
		{
			g_guards[i].name = name;
			g_guards[i].size = size;
			g_guards[i].allocSize = allocSize;
			g_guards[i].active = true;
			return;
		}
	}
	if (g_guardCount < kMaxGuardRegions)
	{
		g_guards[g_guardCount++] = GuardRegion{
			name,
			reinterpret_cast<uintptr_t>(base),
			size,
			allocSize,
			true
		};
	}
}

void RTAccessRecorder::unregisterGuardRegion(void* base)
{
	if (!base)
		return;
	std::lock_guard<std::mutex> lock(g_guardMutex);
	const uintptr_t addr = reinterpret_cast<uintptr_t>(base);
	for (size_t i = 0; i < g_guardCount; ++i)
	{
		if (g_guards[i].base == addr && g_guards[i].active)
		{
			g_guards[i].active = false;
#if defined(__linux__) || defined(__APPLE__)
			if (g_guardEnabled.load(std::memory_order_relaxed))
				mprotect(base, g_guards[i].allocSize, PROT_READ | PROT_WRITE);
#endif
			return;
		}
	}
}

void RTAccessRecorder::dump()
{
	if (g_dumped.exchange(true, std::memory_order_acq_rel))
		return;
	if (!g_enabled.load(std::memory_order_relaxed) || g_outPath.empty())
		return;
#if defined(__linux__) || defined(__APPLE__)
	setGuardsProtection(PROT_READ | PROT_WRITE);
	g_guardEnabled.store(false, std::memory_order_release);
#endif

	std::set<uintptr_t> pcsToResolve;
	for (size_t i = 0; i < kTableCapacity; ++i)
	{
		if (g_table[i].occupied.load(std::memory_order_acquire) == 2 && g_table[i].callerPc != 0)
			pcsToResolve.insert(g_table[i].callerPc);
	}
	const uint32_t faultHead = g_faultHead.load(std::memory_order_acquire);
	const uint32_t faultTail = g_faultTail.load(std::memory_order_acquire);
	const uint32_t faultCount = std::min<uint32_t>(faultHead - faultTail, static_cast<uint32_t>(kFaultRingCapacity));
	for (uint32_t i = 0; i < faultCount; ++i)
	{
		const FaultEvent& ev = g_faultRing[(faultTail + i) & kFaultRingMask];
		if (ev.pc != 0)
			pcsToResolve.insert(ev.pc);
	}

	const auto resolvedPcs = resolvePcs(pcsToResolve);

	struct FieldSummary
	{
		std::map<RTAccessPhase, std::set<std::string>> writers;
		std::map<RTAccessPhase, std::set<std::string>> readers;
	};
	std::map<std::string, FieldSummary> fields;

	for (size_t i = 0; i < kTableCapacity; ++i)
	{
		const Entry& e = g_table[i];
		if (e.occupied.load(std::memory_order_acquire) != 2)
			continue;
		const RTAccessPhase phase = static_cast<RTAccessPhase>(e.phase);
		std::string site = normalizePath(e.file) + ":" + std::to_string(e.line);
		if (e.callerPc != 0)
		{
			auto it = resolvedPcs.find(e.callerPc);
			if (it != resolvedPcs.end())
				site += "<-" + it->second;
		}
		auto& summary = fields[e.field ? e.field : "?"];
		if (e.isWrite)
			summary.writers[phase].insert(site);
		else
			summary.readers[phase].insert(site);
	}

	for (uint32_t i = 0; i < faultCount; ++i)
	{
		const FaultEvent& ev = g_faultRing[(faultTail + i) & kFaultRingMask];
		if (ev.regionIndex >= g_guardCount)
			continue;
		const RTAccessPhase phase = static_cast<RTAccessPhase>(ev.phase);
		if (phase == RTAccessPhase::None)
			continue;
		char fieldBuf[128];
		std::snprintf(fieldBuf, sizeof(fieldBuf), "%s+0x%x", g_guards[ev.regionIndex].name, ev.offset);
		std::string site = "guard";
		auto it = resolvedPcs.find(ev.pc);
		if (it != resolvedPcs.end())
			site = it->second;
		fields[fieldBuf].writers[phase].insert(site);
	}

	FILE* fp = std::fopen(g_outPath.c_str(), "w");
	if (!fp)
	{
		std::fprintf(stderr, "RTAccessRecorder: failed to open %s\n", g_outPath.c_str());
		return;
	}
	std::fprintf(fp, "field\twriter_phases_and_sites\treader_phases_and_sites\tconflict\n");
	size_t conflictCount = 0;
	for (const auto& [field, summary] : fields)
	{
		const bool drawReads = summary.readers.count(RTAccessPhase::Draw) > 0;
		const bool drawWrites = summary.writers.count(RTAccessPhase::Draw) > 0;
		const bool overlapReads =
			summary.readers.count(RTAccessPhase::LogicUpdate) > 0 ||
			summary.readers.count(RTAccessPhase::PostDraw) > 0;
		const bool overlapWrites =
			summary.writers.count(RTAccessPhase::LogicUpdate) > 0 ||
			summary.writers.count(RTAccessPhase::PostDraw) > 0;
		const bool conflict = (drawReads && overlapWrites) || (drawWrites && (overlapReads || overlapWrites));
		if (conflict)
			++conflictCount;
		const std::string writersStr = joinPhaseSites(summary.writers);
		const std::string readersStr = joinPhaseSites(summary.readers);
		std::fprintf(fp, "%s\t%s\t%s\t%s\n",
			field.c_str(),
			writersStr.c_str(),
			readersStr.c_str(),
			conflict ? "yes" : "no");
	}
	std::fclose(fp);
	std::fprintf(stderr, "RT_ACCESS_SUMMARY fields=%zu conflicts=%zu out=%s\n",
		fields.size(), conflictCount, g_outPath.c_str());
	std::fflush(stderr);
}

#endif
