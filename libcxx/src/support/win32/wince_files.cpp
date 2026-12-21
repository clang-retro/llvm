//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// The file functions for Windows CE: see include/win32_ansi_files.h.
//
// coredll.dll has the Unicode file functions, but Windows CE has no current
// directory: each name must be a full name. The C library (picolibc) keeps
// a current directory. These functions make each name full with it
// (_wfullpath), and then call the coredll.dll function. They also stand in
// for the functions that coredll.dll does not have.

#define _LIBCPP_WIN32_ANSI_FILES_IMPL
#include "include/win32_ansi_files.h"

#if defined(_LIBCPP_WIN32_ANSI_FILES) && defined(_WIN32_WCE)

#  include <direct.h>
#  include <stdlib.h>

namespace {

// The full name of a name, with the current directory of the C library.
// ok is false (with the last error set) if the name is too long.
struct full_name {
  wchar_t s[MAX_PATH];
  bool ok;
  explicit full_name(LPCWSTR name) {
    ok = _wfullpath(s, name, MAX_PATH) != nullptr;
    if (!ok)
      SetLastError(ERROR_FILENAME_EXCED_RANGE);
  }
};

// Copy the string in into out[size], with the result of the functions that
// fill a buffer: the length without the null if it fits, otherwise the size
// that out must have.
DWORD copy_result(LPCWSTR in, LPWSTR out, DWORD size) {
  DWORD n = static_cast<DWORD>(wcslen(in));
  if (n >= size || !out)
    return n + 1;
  memcpy(out, in, (n + 1) * sizeof(wchar_t));
  return n;
}

} // namespace

extern "C" {

// Windows CE can't open a directory, and has no ntdll.dll.
bool __libcpp_win32_ansi_only() { return true; }

BOOL WINAPI __libcpp_CreateDirectoryW(LPCWSTR name, LPSECURITY_ATTRIBUTES sa) {
  full_name f(name);
  return f.ok && CreateDirectoryW(f.s, sa);
}

HANDLE WINAPI __libcpp_CreateFileW(
    LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags, HANDLE tmpl) {
  full_name f(name);
  if (!f.ok)
    return INVALID_HANDLE_VALUE;
  // Windows CE can't open a directory, so it has no use for these.
  flags &= ~(FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT);
  return CreateFileW(f.s, access, share, sa, disposition, flags, tmpl);
}

// Windows CE has no hard links.
BOOL WINAPI __libcpp_CreateHardLinkW(LPCWSTR, LPCWSTR, LPSECURITY_ATTRIBUTES) {
  SetLastError(ERROR_NOT_SUPPORTED);
  return FALSE;
}

HANDLE WINAPI __libcpp_FindFirstFileW(LPCWSTR name, LPWIN32_FIND_DATAW data) {
  full_name f(name);
  return f.ok ? FindFirstFileW(f.s, data) : INVALID_HANDLE_VALUE;
}

BOOL WINAPI __libcpp_FindNextFileW(HANDLE h, LPWIN32_FIND_DATAW data) { return FindNextFileW(h, data); }

// The current directory of the C library.
DWORD WINAPI __libcpp_GetCurrentDirectoryW(DWORD size, LPWSTR out) {
  wchar_t cwd[MAX_PATH];
  if (!_wgetcwd(cwd, MAX_PATH)) {
    SetLastError(ERROR_FILENAME_EXCED_RANGE);
    return 0;
  }
  return copy_result(cwd, out, size);
}

BOOL WINAPI
__libcpp_GetDiskFreeSpaceExW(LPCWSTR name, PULARGE_INTEGER avail, PULARGE_INTEGER total, PULARGE_INTEGER free) {
  full_name f(name);
  return f.ok && GetDiskFreeSpaceExW(f.s, avail, total, free);
}

DWORD WINAPI __libcpp_GetFileAttributesW(LPCWSTR name) {
  full_name f(name);
  return f.ok ? GetFileAttributesW(f.s) : INVALID_FILE_ATTRIBUTES;
}

DWORD WINAPI __libcpp_GetFullPathNameW(LPCWSTR name, DWORD size, LPWSTR out, LPWSTR* file_part) {
  full_name f(name);
  if (!f.ok)
    return 0;
  DWORD r = copy_result(f.s, out, size);
  if (file_part && r < size) {
    LPWSTR last = nullptr;
    for (LPWSTR p = out; *p; ++p)
      if (*p == L'\\' || *p == L'/')
        last = p + 1;
    *file_part = last && *last ? last : nullptr;
  }
  return r;
}

DWORD WINAPI __libcpp_GetTempPathW(DWORD size, LPWSTR out) { return GetTempPathW(size, out); }

// Windows CE has no MoveFileEx. Replacing a file is deleting it and moving
// the other one, so another program can see neither for a moment.
BOOL WINAPI __libcpp_MoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags) {
  full_name a(from), b(to);
  if (!a.ok || !b.ok)
    return FALSE;
  if (MoveFileW(a.s, b.s))
    return TRUE;
  DWORD e = GetLastError();
  if (!(flags & MOVEFILE_REPLACE_EXISTING) || (e != ERROR_ALREADY_EXISTS && e != ERROR_FILE_EXISTS))
    return FALSE;
  DWORD attr = GetFileAttributesW(b.s);
  if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) {
    SetLastError(e);
    return FALSE;
  }
  return DeleteFileW(b.s) && MoveFileW(a.s, b.s);
}

BOOL WINAPI __libcpp_RemoveDirectoryW(LPCWSTR name) {
  full_name f(name);
  return f.ok && RemoveDirectoryW(f.s);
}

BOOL WINAPI __libcpp_DeleteFileW(LPCWSTR name) {
  full_name f(name);
  return f.ok && DeleteFileW(f.s);
}

// Sets the current directory of the C library.
BOOL WINAPI __libcpp_SetCurrentDirectoryW(LPCWSTR name) { return _wchdir(name) == 0; }

BOOL WINAPI __libcpp_SetFileAttributesW(LPCWSTR name, DWORD attributes) {
  full_name f(name);
  return f.ok && SetFileAttributesW(f.s, attributes);
}

// Windows CE has no SetFilePointerEx.
BOOL WINAPI __libcpp_SetFilePointerEx(HANDLE h, LARGE_INTEGER distance, PLARGE_INTEGER pos, DWORD method) {
  LONG high = distance.HighPart;
  SetLastError(NO_ERROR);
  DWORD low = SetFilePointer(h, distance.LowPart, &high, method);
  if (low == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR)
    return FALSE;
  if (pos) {
    pos->LowPart  = low;
    pos->HighPart = high;
  }
  return TRUE;
}

// Windows CE has no GetSystemTimeAsFileTime.
void WINAPI __libcpp_GetSystemTimeAsFileTime(LPFILETIME ft) {
  SYSTEMTIME st;
  GetSystemTime(&st);
  SystemTimeToFileTime(&st, ft);
}

} // extern "C"

#endif // _LIBCPP_WIN32_ANSI_FILES && _WIN32_WCE
