#pragma once

#include <cstddef>
#include <cstdint>

#ifdef RTS_RT_ACCESS_RECORDER

#include <source_location>
#include <string>

enum class RTAccessPhase : uint8_t
{
	None = 0,
	LogicUpdate = 1,
	ClientUpdate = 2,
	Prepare = 3,
	Draw = 4,
	PostDraw = 5,
	Load = 6,
	Count = 7
};

class RTAccessRecorder
{
public:
	class PhaseScope
	{
	public:
		explicit PhaseScope(RTAccessPhase phase);
		~PhaseScope();
		PhaseScope(const PhaseScope&) = delete;
		PhaseScope& operator=(const PhaseScope&) = delete;
	private:
		RTAccessPhase m_previous;
	};

	static bool enabled();
	static RTAccessPhase currentPhase();
	static RTAccessPhase setPhase(RTAccessPhase phase);
	static bool phasesConflict(uint32_t writerPhaseMask, uint32_t readerPhaseMask);
	static std::string formatCallerSite(uintptr_t pc);
	static void reset();
	static void recordRead(const char* field, const char* file, uint32_t line, uintptr_t callerPc = 0);
	static void recordWrite(const char* field, const char* file, uint32_t line, uintptr_t callerPc = 0);
	static void recordReadObj(const char* field, const void* object, const char* file, uint32_t line, uintptr_t callerPc = 0);
	static void recordWriteObj(const char* field, const void* object, const char* file, uint32_t line, uintptr_t callerPc = 0);
	static void publishObject(const void* object);
	static void retireObject(const void* object);
	static void recordReadLoc(const char* field, const std::source_location& loc = std::source_location::current());
	static void recordWriteLoc(const char* field, const std::source_location& loc = std::source_location::current());
	static void registerGuardRegion(const char* name, void* base, size_t size);
	static void unregisterGuardRegion(void* base);
	static void* allocGuarded(size_t size);
	static void freeGuarded(void* ptr);
	static void dump();
};

#define RT_ACCESS_PHASE_SCOPE(phase) RTAccessRecorder::PhaseScope rtAccessPhaseScope_##__LINE__(phase)
#define RT_ACCESS_READ(field) RTAccessRecorder::recordRead((field), __FILE__, static_cast<uint32_t>(__LINE__), reinterpret_cast<uintptr_t>(__builtin_return_address(0)))
#define RT_ACCESS_WRITE(field) RTAccessRecorder::recordWrite((field), __FILE__, static_cast<uint32_t>(__LINE__), reinterpret_cast<uintptr_t>(__builtin_return_address(0)))
#define RT_ACCESS_READ_OBJ(field, ptr) RTAccessRecorder::recordReadObj((field), (ptr), __FILE__, static_cast<uint32_t>(__LINE__), reinterpret_cast<uintptr_t>(__builtin_return_address(0)))
#define RT_ACCESS_WRITE_OBJ(field, ptr) RTAccessRecorder::recordWriteObj((field), (ptr), __FILE__, static_cast<uint32_t>(__LINE__), reinterpret_cast<uintptr_t>(__builtin_return_address(0)))
#define RT_ACCESS_PUBLISH_OBJ(ptr) RTAccessRecorder::publishObject((ptr))
#define RT_ACCESS_RETIRE_OBJ(ptr) RTAccessRecorder::retireObject((ptr))
#define RT_ACCESS_READ_LOC(field, loc) RTAccessRecorder::recordReadLoc((field), (loc))
#define RT_ACCESS_WRITE_LOC(field, loc) RTAccessRecorder::recordWriteLoc((field), (loc))
#define RT_ACCESS_GUARD_REGISTER(name, base, size) RTAccessRecorder::registerGuardRegion((name), (base), (size))
#define RT_ACCESS_GUARD_UNREGISTER(base) RTAccessRecorder::unregisterGuardRegion((base))

#else

#define RT_ACCESS_PHASE_SCOPE(phase) ((void)0)
#define RT_ACCESS_READ(field) ((void)0)
#define RT_ACCESS_WRITE(field) ((void)0)
#define RT_ACCESS_READ_OBJ(field, ptr) ((void)0)
#define RT_ACCESS_WRITE_OBJ(field, ptr) ((void)0)
#define RT_ACCESS_PUBLISH_OBJ(ptr) ((void)0)
#define RT_ACCESS_RETIRE_OBJ(ptr) ((void)0)
#define RT_ACCESS_READ_LOC(field, loc) ((void)0)
#define RT_ACCESS_WRITE_LOC(field, loc) ((void)0)
#define RT_ACCESS_GUARD_REGISTER(name, base, size) ((void)0)
#define RT_ACCESS_GUARD_UNREGISTER(base) ((void)0)

#endif
