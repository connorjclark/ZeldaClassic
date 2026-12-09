// DIAGNOSTIC ONLY - not for merging.
//
// Finds what overwrites a stack slot in test_config_unchanged_set on Windows x64
// Release, without changing that function's code (instrumenting it made the crash
// go away). With ZC_DIAG_WATCH set:
//
// 1. A hardware execute breakpoint fires on the test's first instruction.
// 2. From the entry rsp, two 8-byte write watchpoints are armed on the slot that
//    holds the has_marker lambda (entry rsp - 0x258, from the test's prologue:
//    5 pushes + sub rsp,0x270, lambda at rsp+0x40).
// 3. Every user-mode write to the slot by this thread is logged with its rip and
//    backtrace. The closure's own initialization is the expected first write.
// 4. On the access violation, the slot contents and fault address are logged.
//
// If the slot changes with no logged write, the writer is another thread or the kernel.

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

#include "test_runner/test_runner.h"

extern TestResults test_config_unchanged_set(bool);

static const DWORD64 SLOT_OFFSET_FROM_ENTRY = 0x258;

static HANDLE g_main_thread = nullptr;
static DWORD64 g_slot = 0;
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
	void* frames[16];
	USHORT n = CaptureStackBackTrace(1, 16, frames, nullptr);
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
}

static void print_slot(const char* what)
{
	unsigned long long v[2];
	memcpy(v, (void*)g_slot, sizeof(v));
	printf("[diag] %s: slot %p = %016llx %016llx\n", what, (void*)g_slot, v[0], v[1]);
}

static LONG CALLBACK veh(EXCEPTION_POINTERS* ep)
{
	auto code = ep->ExceptionRecord->ExceptionCode;
	CONTEXT* ctx = ep->ContextRecord;

	if (code == EXCEPTION_ACCESS_VIOLATION)
	{
		printf("[diag] ACCESS VIOLATION at rip ");
		print_addr("", (void*)ctx->Rip);
		printf("[diag]   %s address %p, rdx=%p rcx=%p rsp=%p\n",
			ep->ExceptionRecord->ExceptionInformation[0] ? "writing" : "reading",
			(void*)ep->ExceptionRecord->ExceptionInformation[1], (void*)ctx->Rdx, (void*)ctx->Rcx,
			(void*)ctx->Rsp);
		if (g_slot)
			print_slot("at crash");
		printf("[diag]   watchpoint writes logged: %d\n", g_hits);
		print_threads();
		fflush(stdout);
		return EXCEPTION_CONTINUE_SEARCH;
	}

	if (code != EXCEPTION_SINGLE_STEP)
		return EXCEPTION_CONTINUE_SEARCH;

	DWORD64 dr6 = ctx->Dr6;
	if (dr6 & 0x4)
	{
		// Execute breakpoint on the test's entry.
		g_slot = ctx->Rsp - SLOT_OFFSET_FROM_ENTRY;
		printf("[diag] entered test_config_unchanged_set, entry rsp=%p, watching slot %p\n", (void*)ctx->Rsp,
			(void*)g_slot);
		print_threads();
		fflush(stdout);
		ctx->Dr0 = g_slot;
		ctx->Dr1 = g_slot + 8;
		ctx->Dr2 = 0;
		// Dr0, Dr1: write (RW=01), 8 bytes (LEN=10). Dr2 off.
		ctx->Dr7 = (1ull << 0) | (1ull << 2) | (0x1ull << 16) | (0x2ull << 18) | (0x1ull << 20) | (0x2ull << 22);
		ctx->Dr6 = 0;
		ctx->EFlags |= 0x10000; // RF: resume without re-hitting the execute breakpoint
		return EXCEPTION_CONTINUE_EXECUTION;
	}
	if (dr6 & 0x3)
	{
		if (g_hits++ < 40)
		{
			printf("[diag] WRITE #%d to slot (dr6=0x%llx) by rip ", g_hits, (unsigned long long)dr6);
			print_addr("", (void*)ctx->Rip);
			print_slot("  now");
			if (g_hits > 6)
				print_backtrace("[diag]     ");
			fflush(stdout);
		}
		ctx->Dr6 = 0;
		return EXCEPTION_CONTINUE_EXECUTION;
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

void diag_arm()
{
	DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_main_thread, 0, FALSE,
		DUPLICATE_SAME_ACCESS);
	AddVectoredExceptionHandler(1, veh);

	void* target = (void*)&test_config_unchanged_set;
	printf("[diag] arming execute breakpoint on test_config_unchanged_set at ");
	print_addr("", target);
	fflush(stdout);

	HANDLE t = CreateThread(nullptr, 0, [](LPVOID target) -> DWORD {
		SuspendThread(g_main_thread);
		CONTEXT ctx = {};
		ctx.ContextFlags = CONTEXT_DEBUG_REGISTERS;
		GetThreadContext(g_main_thread, &ctx);
		ctx.Dr2 = (DWORD64)target;
		// Dr2: execute (RW=00), LEN=00.
		ctx.Dr7 = (1ull << 4);
		BOOL ok = SetThreadContext(g_main_thread, &ctx);
		ResumeThread(g_main_thread);
		printf("[diag] SetThreadContext -> %d\n", ok);
		fflush(stdout);
		return 0;
	}, target, 0, nullptr);
	WaitForSingleObject(t, INFINITE);
	CloseHandle(t);
}

#else

void diag_arm() {}

#endif
