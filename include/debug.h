/*
 *  Copyright (C) 2002-2021  The DOSBox Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along
 *  with this program; if not, write to the Free Software Foundation, Inc.,
 *  51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 */

#ifndef DOSBOX_DEBUG_H
#define DOSBOX_DEBUG_H

#include "dosbox.h"
#include <cstdint>
#include <string>
#include <vector>

#include "native_debug_execution.h"

// Irrecoverable synchronous decoder return/exception: dispose this process.
// Never cleared by debugger stop/resume or script completion.
bool DEBUG_ContinuationUnavailable(void);
void DEBUG_SetupConsole(void);
void DEBUG_DrawScreen(void);
bool DEBUG_Breakpoint(void);
bool DEBUG_IntBreakpoint(uint8_t intNum);
void DEBUG_Enable(bool pressed);
void DEBUG_CheckExecuteBreakpoint(uint16_t seg, uint32_t off);
bool DEBUG_ExitLoop(void);
void DEBUG_NativeDecoderEntered(void);
bool DEBUG_NativeExecutionBudgetExpired(void);
void DEBUG_RefreshPage(char scroll);
Bitu DEBUG_EnableDebugger(void);
#if C_DEBUG
uint64_t GetAddress(uint16_t seg, uint32_t offset);
int32_t DEBUG_Run(int32_t amount, bool quickexit);
#endif
#if C_DEBUG_LUA
bool DEBUG_RunStartupLuaScriptInStoppedState(const char *script_path);
#endif
bool IsDebuggerActive(void);
bool IsDebuggerRunwatch(void);
bool IsDebuggerRunNormal(void);

#if C_DEBUG
bool DEBUG_ParseInterruptArgument(const char *argument, uint8_t &interrupt);
#if C_HEAVY_DEBUG
void DEBUG_ParseLogArgument(const char *argument, int &count);
#endif
bool DEBUG_AgentStep(bool over, bool* continued);
bool DEBUG_ExecuteSessionCommand(const char* command, NativeDebug::Attachment attachment);
NativeDebug::Attachment DEBUG_AttachNativeExecution(NativeDebug::Frontend frontend, uint64_t principal);
bool DEBUG_AdmitNativeEffect(NativeDebug::Attachment attachment);
NativeDebug::Admission DEBUG_RequestNativeExecution(NativeDebug::Request request);
bool DEBUG_ResumeNativeExecution(NativeDebug::Frontend frontend, bool watch, bool retrace, NativeDebug::Attachment attachment);
bool DEBUG_NativeExecutionPending(void);
// Ingress must not run during activation or its callback tail.
bool DEBUG_NativeExecutionInFlight(void);
NativeDebug::Context DEBUG_NativeExecutionContext(void);
const NativeDebug::Result *DEBUG_NativeExecutionResult(NativeDebug::Attachment attachment);
bool DEBUG_ReleaseNativeExecutionResult(NativeDebug::Attachment attachment, uint64_t operation);
bool DEBUG_DetachNativeExecution(NativeDebug::Attachment attachment);
bool DEBUG_AgentResumeAfterTerminate(void);
uint64_t DEBUG_NativeExecutionOperation(void);
void DEBUG_AgentBeginTarget(void);
void DEBUG_AgentTargetTerminated(uint16_t psp);
bool DEBUG_AgentEndTarget(void);
bool DEBUG_AgentCanStartTarget(void);
void DEBUG_MachineOwnerDeparting(uint64_t token);
// Complete decoder callbacks after debugger request/evaluator unwind.
Bits DEBUG_DispatchNativeExecution(void);
bool DEBUG_DeferPredicateInstruction(void);
uint64_t DEBUG_AgentEntryBreakpointSequence(void);
bool DEBUG_AgentCreateExecutionBreakpoint(uint16_t seg, uint32_t off, bool once, uint64_t* handle);
bool DEBUG_AgentCreateMemoryBreakpoint(uint16_t seg, uint32_t off, bool protected_mode, bool linear, uint64_t* handle);
bool DEBUG_AgentDeleteBreakpoint(uint64_t handle);
uint64_t DEBUG_AgentConsumeLastBreakpoint(void);
void DEBUG_AgentClearLastBreakpoint(void);
bool DEBUG_AgentBeginOutputCapture(void);
std::string DEBUG_AgentEndOutputCapture(void);
#if C_HEAVY_DEBUG
struct DEBUG_AgentTraceEvent {
    uint16_t cs = 0;
    uint32_t instruction_pointer = 0;
    uint32_t eax = 0;
    uint32_t ebx = 0;
    uint32_t ecx = 0;
    uint32_t edx = 0;
    uint32_t esi = 0;
    uint32_t edi = 0;
    uint32_t ebp = 0;
    uint32_t esp = 0;
    uint16_t ds = 0;
    uint16_t es = 0;
    uint16_t fs = 0;
    uint16_t gs = 0;
    uint16_t ss = 0;
    uint32_t flags = 0;
    std::string instruction;
    std::string analysis;
};
bool DEBUG_AgentStartTrace(uint32_t instruction_count);
bool DEBUG_AgentStopTrace(uint32_t* event_count);
bool DEBUG_AgentTraceIsActive(void);
void DEBUG_AgentCopyTraceEvents(std::vector<DEBUG_AgentTraceEvent>* events);
#endif
#endif

extern Bitu cycle_count;
extern Bitu debugCallback;

#ifdef C_HEAVY_DEBUG
bool DEBUG_HeavyIsBreakpoint(void);
void DEBUG_HeavyWriteLogInstruction(void);
#endif

#endif
