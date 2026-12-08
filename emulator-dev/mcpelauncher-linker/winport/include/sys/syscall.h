// sys/syscall.h for the Windows build: included by async_safe_log.cpp, whose
// only syscall() references sit inside a disabled #if 0 block. Empty on
// purpose - there are no Linux syscalls on Windows.
#pragma once
