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
constexpr size_t kObjTableCapacity = 1u << 20;
constexpr size_t kObjTableMask = kObjTableCapacity - 1;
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

struct ObjectEntry
{
	const char* field;
	const void* object;
	std::atomic<uint32_t> writerPhaseMask;
	std::atomic<uint32_t> readerPhaseMask;
	std::atomic<uint32_t> retiredObjects;
	std::atomic<uint32_t> retiredConflicts;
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
ObjectEntry g_objTable[kObjTableCapacity];
std::mutex g_objIndexMutex;
std::unordered_map<const void*, std::vector<size_t>> g_objSlotIndex;
thread_local uint8_t t_phase = static_cast<uint8_t>(RTAccessPhase::None);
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
	case RTAccessPhase::Load: return "load";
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

uint64_t hashObjKey(const char* field, const void* object)
{
	uint64_t h = 14695981039346656037ull;
	auto mix = [&](uint64_t v)
	{
		h ^= v;
		h *= 1099511628211ull;
	};
	mix(reinterpret_cast<uintptr_t>(field));
	mix(reinterpret_cast<uintptr_t>(object));
	return h;
}

void insertObjectPhase(const char* field, const void* object, uint8_t phase, uint8_t isWrite)
{
	const uint32_t bit = 1u << phase;
	const uint64_t h = hashObjKey(field, object);
	size_t idx = static_cast<size_t>(h) & kObjTableMask;
	for (size_t probe = 0; probe < 128; ++probe)
	{
		ObjectEntry& slot = g_objTable[idx];
		uint8_t state = slot.occupied.load(std::memory_order_acquire);
		if (state == 2)
		{
			if (slot.field == field && slot.object == object)
			{
				auto& mask = isWrite ? slot.writerPhaseMask : slot.readerPhaseMask;
				if ((mask.load(std::memory_order_relaxed) & bit) == 0)
					mask.fetch_or(bit, std::memory_order_relaxed);
				return;
			}
		}
		else if (state == 0)
		{
			uint8_t expected = 0;
			if (slot.occupied.compare_exchange_strong(expected, 1, std::memory_order_acq_rel))
			{
				slot.field = field;
				slot.object = object;
				slot.writerPhaseMask.store(isWrite ? bit : 0u, std::memory_order_relaxed);
				slot.readerPhaseMask.store(isWrite ? 0u : bit, std::memory_order_relaxed);
				slot.retiredObjects.store(0u, std::memory_order_relaxed);
				slot.retiredConflicts.store(0u, std::memory_order_relaxed);
				slot.occupied.store(2, std::memory_order_release);
				if (object != nullptr)
				{
					std::lock_guard<std::mutex> lock(g_objIndexMutex);
					g_objSlotIndex[object].push_back(idx);
				}
				return;
			}
			continue;
		}
		idx = (idx + 1) & kObjTableMask;
	}
}

void insertEntry(const char* field, const void* object, const char* file, uint32_t line, uint8_t phase, uint8_t isWrite, uintptr_t callerPc)
{
	if (phase == static_cast<uint8_t>(RTAccessPhase::None))
		return;
	insertObjectPhase(field, object, phase, isWrite);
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
			ev.phase = t_phase;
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
		out[pc] = RTAccessRecorder::formatCallerSite(pc);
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
	: m_previous(RTAccessRecorder::currentPhase())
{
	if (m_previous != RTAccessPhase::Load)
		m_previous = RTAccessRecorder::setPhase(phase);
}

RTAccessRecorder::PhaseScope::~PhaseScope()
{
	if (m_previous != RTAccessPhase::Load)
		RTAccessRecorder::setPhase(m_previous);
}

bool RTAccessRecorder::enabled()
{
	ensureInitialized();
	return g_enabled.load(std::memory_order_relaxed);
}

RTAccessPhase RTAccessRecorder::currentPhase()
{
	return static_cast<RTAccessPhase>(t_phase);
}

RTAccessPhase RTAccessRecorder::setPhase(RTAccessPhase phase)
{
	ensureInitialized();
	const RTAccessPhase prev = static_cast<RTAccessPhase>(t_phase);
	t_phase = static_cast<uint8_t>(phase);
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

bool RTAccessRecorder::phasesConflict(uint32_t writerPhaseMask, uint32_t readerPhaseMask)
{
	const uint32_t drawBit = 1u << static_cast<uint32_t>(RTAccessPhase::Draw);
	const uint32_t overlapMask =
		(1u << static_cast<uint32_t>(RTAccessPhase::LogicUpdate)) |
		(1u << static_cast<uint32_t>(RTAccessPhase::PostDraw));
	const bool drawReads = (readerPhaseMask & drawBit) != 0;
	const bool drawWrites = (writerPhaseMask & drawBit) != 0;
	const bool overlapReads = (readerPhaseMask & overlapMask) != 0;
	const bool overlapWrites = (writerPhaseMask & overlapMask) != 0;
	return (drawReads && overlapWrites) || (drawWrites && (overlapReads || overlapWrites));
}

std::string RTAccessRecorder::formatCallerSite(uintptr_t pc)
{
#if defined(__linux__) || defined(__APPLE__)
	Dl_info info{};
	if (dladdr(reinterpret_cast<void*>(pc), &info))
	{
		if (info.dli_sname && *info.dli_sname)
		{
			char buf[512];
			const uintptr_t diff = info.dli_saddr ? (pc - reinterpret_cast<uintptr_t>(info.dli_saddr)) : 0;
			std::snprintf(buf, sizeof(buf), "%s+0x%lx", info.dli_sname, static_cast<unsigned long>(diff));
			return buf;
		}
		if (info.dli_fname && *info.dli_fname)
		{
			const char* base = std::strrchr(info.dli_fname, '/');
			base = base ? (base + 1) : info.dli_fname;
			const uintptr_t off = pc - reinterpret_cast<uintptr_t>(info.dli_fbase);
			char buf[512];
			std::snprintf(buf, sizeof(buf), "%s+0x%lx", base, static_cast<unsigned long>(off));
			return buf;
		}
	}
#endif
	char buf[64];
	std::snprintf(buf, sizeof(buf), "?+0x%lx", static_cast<unsigned long>(pc));
	return buf;
}

void RTAccessRecorder::publishObject(const void* object)
{
	if (!object || !g_enabled.load(std::memory_order_relaxed))
		return;
	std::lock_guard<std::mutex> lock(g_objIndexMutex);
	auto it = g_objSlotIndex.find(object);
	if (it == g_objSlotIndex.end())
		return;
	const uint32_t drawBit = 1u << static_cast<uint32_t>(RTAccessPhase::Draw);
	for (size_t idx : it->second)
	{
		const ObjectEntry& slot = g_objTable[idx];
		if (slot.occupied.load(std::memory_order_acquire) != 2)
			continue;
		if ((slot.writerPhaseMask.load(std::memory_order_relaxed) & drawBit) != 0 ||
			(slot.readerPhaseMask.load(std::memory_order_relaxed) & drawBit) != 0)
			return;
	}
	for (size_t idx : it->second)
	{
		ObjectEntry& slot = g_objTable[idx];
		if (slot.occupied.load(std::memory_order_acquire) != 2)
			continue;
		slot.writerPhaseMask.store(0, std::memory_order_relaxed);
		slot.readerPhaseMask.store(0, std::memory_order_relaxed);
	}
}

void RTAccessRecorder::retireObject(const void* object)
{
	if (!object || !g_enabled.load(std::memory_order_relaxed))
		return;
	std::lock_guard<std::mutex> lock(g_objIndexMutex);
	auto it = g_objSlotIndex.find(object);
	if (it == g_objSlotIndex.end())
		return;
	for (size_t idx : it->second)
	{
		ObjectEntry& slot = g_objTable[idx];
		if (slot.occupied.load(std::memory_order_acquire) != 2)
			continue;
		const uint32_t w = slot.writerPhaseMask.exchange(0, std::memory_order_acq_rel);
		const uint32_t r = slot.readerPhaseMask.exchange(0, std::memory_order_acq_rel);
		if (w != 0 || r != 0)
		{
			slot.retiredObjects.fetch_add(1, std::memory_order_relaxed);
			if (phasesConflict(w, r))
				slot.retiredConflicts.fetch_add(1, std::memory_order_relaxed);
		}
	}
}

void RTAccessRecorder::reset()
{
	ensureInitialized();
	for (size_t i = 0; i < kTableCapacity; ++i)
		g_table[i].occupied.store(0, std::memory_order_relaxed);
	for (size_t i = 0; i < kObjTableCapacity; ++i)
	{
		g_objTable[i].writerPhaseMask.store(0, std::memory_order_relaxed);
		g_objTable[i].readerPhaseMask.store(0, std::memory_order_relaxed);
		g_objTable[i].retiredObjects.store(0, std::memory_order_relaxed);
		g_objTable[i].retiredConflicts.store(0, std::memory_order_relaxed);
		g_objTable[i].occupied.store(0, std::memory_order_relaxed);
	}
	{
		std::lock_guard<std::mutex> lock(g_objIndexMutex);
		g_objSlotIndex.clear();
	}
	g_faultTail.store(g_faultHead.load(std::memory_order_acquire), std::memory_order_release);
	g_dumped.store(false, std::memory_order_release);
}

void RTAccessRecorder::recordRead(const char* field, const char* file, uint32_t line, uintptr_t callerPc)
{
	recordReadObj(field, nullptr, file, line, callerPc);
}

void RTAccessRecorder::recordWrite(const char* field, const char* file, uint32_t line, uintptr_t callerPc)
{
	recordWriteObj(field, nullptr, file, line, callerPc);
}

void RTAccessRecorder::recordReadObj(const char* field, const void* object, const char* file, uint32_t line, uintptr_t callerPc)
{
	if (!g_enabled.load(std::memory_order_relaxed))
		return;
	const uint8_t phase = t_phase;
	if (phase == static_cast<uint8_t>(RTAccessPhase::None))
		return;
	insertEntry(field, object, file, line, phase, 0, callerPc);
}

void RTAccessRecorder::recordWriteObj(const char* field, const void* object, const char* file, uint32_t line, uintptr_t callerPc)
{
	if (!g_enabled.load(std::memory_order_relaxed))
		return;
	const uint8_t phase = t_phase;
	if (phase == static_cast<uint8_t>(RTAccessPhase::None))
		return;
	insertEntry(field, object, file, line, phase, 1, callerPc);
}

void RTAccessRecorder::recordReadLoc(const char* field, const std::source_location& loc)
{
	if (!g_enabled.load(std::memory_order_relaxed))
		return;
	const uint8_t phase = t_phase;
	if (phase == static_cast<uint8_t>(RTAccessPhase::None))
		return;
	insertEntry(field, nullptr, loc.file_name(), loc.line(), phase, 0, 0);
}

void RTAccessRecorder::recordWriteLoc(const char* field, const std::source_location& loc)
{
	if (!g_enabled.load(std::memory_order_relaxed))
		return;
	const uint8_t phase = t_phase;
	if (phase == static_cast<uint8_t>(RTAccessPhase::None))
		return;
	insertEntry(field, nullptr, loc.file_name(), loc.line(), phase, 1, 0);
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
		std::unordered_map<const void*, std::pair<uint32_t, uint32_t>> objectMasks;
		size_t retiredObjects = 0;
		size_t retiredConflicts = 0;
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

	for (size_t i = 0; i < kObjTableCapacity; ++i)
	{
		const ObjectEntry& e = g_objTable[i];
		if (e.occupied.load(std::memory_order_acquire) != 2)
			continue;
		auto& summary = fields[e.field ? e.field : "?"];
		summary.retiredObjects += e.retiredObjects.load(std::memory_order_relaxed);
		summary.retiredConflicts += e.retiredConflicts.load(std::memory_order_relaxed);
		const uint32_t w = e.writerPhaseMask.load(std::memory_order_relaxed);
		const uint32_t r = e.readerPhaseMask.load(std::memory_order_relaxed);
		if (w != 0 || r != 0)
		{
			auto& masks = summary.objectMasks[e.object];
			masks.first |= w;
			masks.second |= r;
		}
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
		auto& summary = fields[fieldBuf];
		summary.writers[phase].insert(site);
		summary.objectMasks[nullptr].first |= (1u << static_cast<uint32_t>(phase));
	}

	FILE* fp = std::fopen(g_outPath.c_str(), "w");
	if (!fp)
	{
		std::fprintf(stderr, "RTAccessRecorder: failed to open %s\n", g_outPath.c_str());
		return;
	}
	std::fprintf(fp, "field\tobjects\tconflict_objects\twriter_phases_and_sites\treader_phases_and_sites\tconflict\n");
	size_t conflictCount = 0;
	for (const auto& [field, summary] : fields)
	{
		uint32_t nullWriters = 0;
		uint32_t nullReaders = 0;
		auto nullIt = summary.objectMasks.find(nullptr);
		if (nullIt != summary.objectMasks.end())
		{
			nullWriters = nullIt->second.first;
			nullReaders = nullIt->second.second;
		}
		size_t objectCount = summary.objectMasks.size() + summary.retiredObjects;
		size_t conflictObjects = summary.retiredConflicts;
		for (const auto& [obj, masks] : summary.objectMasks)
		{
			const uint32_t wMask = obj ? (masks.first | nullWriters) : masks.first;
			const uint32_t rMask = obj ? (masks.second | nullReaders) : masks.second;
			if (phasesConflict(wMask, rMask))
				++conflictObjects;
		}
		const bool conflict = conflictObjects > 0;
		if (conflict)
			++conflictCount;
		const std::string writersStr = joinPhaseSites(summary.writers);
		const std::string readersStr = joinPhaseSites(summary.readers);
		std::fprintf(fp, "%s\t%zu\t%zu\t%s\t%s\t%s\n",
			field.c_str(),
			objectCount,
			conflictObjects,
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
