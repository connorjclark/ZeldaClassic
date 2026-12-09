// DIAGNOSTIC ONLY - not for merging.
//
// Finds what overwrites a stack slot in test_config_unchanged_set on Windows x64
// Release. A hardware write watchpoint (debug registers, this thread only) reports
// the instruction and backtrace of any user-mode write by this thread. If the
// watched value changes with no report, the writer is another thread or the kernel.

#include <cstdint>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>

static const unsigned char* g_addr = nullptr;
static size_t g_size = 0;
static uint64_t g_last[2] = {};
static HANDLE g_main_thread = nullptr;
static PVOID g_veh = nullptr;
static int g_hits = 0;

static void print_addr(const char* prefix, const void* p)
{
	HMODULE mod = nullptr;
	char name[MAX_PATH] = "?";
	if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			(LPCSTR)p, &mod) && mod)
	{
		GetModuleFileNameA(mod, name, sizeof(name));
		const char* base = strrchr(name, '\\');
		printf("%s%p  %s+0x%llx\n", prefix, p, base ? base + 1 : name,
			(unsigned long long)((const char*)p - (const char*)mod));
	}
	else
		printf("%s%p  (no module)\n", prefix, p);
}

static void print_backtrace(const char* prefix)
{
	void* frames[32];
	USHORT n = CaptureStackBackTrace(0, 32, frames, nullptr);
	for (USHORT i = 0; i < n; i++)
	{
		char p[64];
		snprintf(p, sizeof(p), "%s#%u ", prefix, i);
		print_addr(p, frames[i]);
	}
}

static void print_threads()
{
	typedef LONG (WINAPI *NtQIT)(HANDLE, int, PVOID, ULONG, PULONG);
	static NtQIT qit = (NtQIT)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationThread");
	DWORD pid = GetCurrentProcessId();
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
	if (snap == INVALID_HANDLE_VALUE)
		return;
	THREADENTRY32 te = {sizeof(te)};
	for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
	{
		if (te.th32OwnerProcessID != pid)
			continue;
		void* start = nullptr;
		HANDLE h = OpenThread(THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
		if (h && qit)
			qit(h, 9 /* ThreadQuerySetWin32StartAddress */, &start, sizeof(start), nullptr);
		if (h)
			CloseHandle(h);
		char p[64];
		snprintf(p, sizeof(p), "[diag]   thread %lu%s start ", te.th32ThreadID,
			te.th32ThreadID == GetCurrentThreadId() ? " (this)" : "");
		print_addr(p, start);
	}
	CloseHandle(snap);
	fflush(stdout);
}

static LONG CALLBACK veh(EXCEPTION_POINTERS* ep)
{
	if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !g_addr)
		return EXCEPTION_CONTINUE_SEARCH;
	DWORD64 dr6 = ep->ContextRecord->Dr6;
	if (!(dr6 & 0x3))
		return EXCEPTION_CONTINUE_SEARCH;
	if (g_hits++ < 20)
	{
		uint64_t now[2];
		memcpy(now, g_addr, sizeof(now));
		printf("[diag] WATCHPOINT HIT dr6=0x%llx value now %016llx %016llx\n", (unsigned long long)dr6,
			(unsigned long long)now[0], (unsigned long long)now[1]);
		print_addr("[diag]   writer rip ", (void*)ep->ContextRecord->Rip);
		printf("[diag]   rsp=%p\n", (void*)ep->ContextRecord->Rsp);
		print_backtrace("[diag]   ");
		fflush(stdout);
	}
	ep->ContextRecord->Dr6 = 0;
	return EXCEPTION_CONTINUE_EXECUTION;
}

static void set_debug_regs(bool on)
{
	struct Args { bool on; } args{on};
	HANDLE t = CreateThread(nullptr, 0, [](LPVOID a) -> DWORD {
		bool on = ((Args*)a)->on;
		SuspendThread(g_main_thread);
		CONTEXT ctx = {};
		ctx.ContextFlags = CONTEXT_DEBUG_REGISTERS;
		GetThreadContext(g_main_thread, &ctx);
		if (on)
		{
			// Two 8-byte write watchpoints (R/W=01, LEN=10 means 8 bytes).
			ctx.Dr0 = (DWORD64)g_addr;
			ctx.Dr1 = (DWORD64)(g_addr + 8);
			ctx.Dr7 = (1ull << 0) | (1ull << 2) | (0x1ull << 16) | (0x2ull << 18) | (0x1ull << 20) | (0x2ull << 22);
		}
		else
		{
			ctx.Dr0 = ctx.Dr1 = 0;
			ctx.Dr7 = 0;
		}
		BOOL ok = SetThreadContext(g_main_thread, &ctx);
		ResumeThread(g_main_thread);
		printf("[diag] SetThreadContext(%s) -> %d\n", on ? "on" : "off", ok);
		fflush(stdout);
		return 0;
	}, &args, 0, nullptr);
	WaitForSingleObject(t, INFINITE);
	CloseHandle(t);
}

void diag_watch_begin(const void* p, size_t size)
{
	g_addr = (const unsigned char*)p;
	g_size = size;
	memcpy(g_last, g_addr, sizeof(g_last));
	DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_main_thread, 0, FALSE,
		DUPLICATE_SAME_ACCESS);
	g_veh = AddVectoredExceptionHandler(1, veh);
	printf("[diag] watching %p (%zu bytes) = %016llx %016llx\n", p, size, (unsigned long long)g_last[0],
		(unsigned long long)g_last[1]);
	print_threads();
	set_debug_regs(true);
}

void diag_watch_end()
{
	if (!g_addr)
		return;
	set_debug_regs(false);
	RemoveVectoredExceptionHandler(g_veh);
	CloseHandle(g_main_thread);
	g_addr = nullptr;
}

void diag_snap(const char* tag)
{
	if (!g_addr)
		return;
	uint64_t now[2];
	memcpy(now, g_addr, sizeof(now));
	bool changed = memcmp(now, g_last, sizeof(now)) != 0;
	printf("[diag] %-40s %016llx %016llx%s\n", tag, (unsigned long long)now[0], (unsigned long long)now[1],
		changed ? "   <== CHANGED" : "");
	if (changed)
	{
		print_threads();
		memcpy(g_last, now, sizeof(now));
	}
	fflush(stdout);
}

#else

void diag_watch_begin(const void*, size_t) {}
void diag_watch_end() {}
void diag_snap(const char*) {}

#endif
