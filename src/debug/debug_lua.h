/*
 *  Copyright (C) 2002-2026  The DOSBox Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */

#ifndef DOSBOX_DEBUG_LUA_H
#define DOSBOX_DEBUG_LUA_H

#include "dosbox.h"

#if C_DEBUG_LUA

struct DebuggerStopEvent;
bool Debugger_LuaPredicateSelect(uint64_t id, uint16_t cs, uint32_t ip, uint64_t hits);
bool Debugger_PredicateHeld();
bool Debugger_PredicatePending();
bool Debugger_LuaPredicateChannelHealthy();
bool Debugger_LuaPredicateRequestPending();
void Debugger_PredicateResolved(bool suppress, const char *diagnostic);
struct DebuggerRegisters;
const DebuggerRegisters &Debugger_PredicateRegisters();
uint32_t Debugger_PredicateTick();
bool Debugger_PredicateTasksUnchanged();


void Debugger_LuaLivePump();
void Debugger_EntryLaunchHold();
void Debugger_EntryLoaded(const char *name,uint16_t psp,uint16_t load,uint16_t cs,uint16_t ip,const char *executable="");
void Debugger_EntryMaintain();
bool Debugger_LuaLiveConfigured();
bool Debugger_LuaInLiveService();
void Debugger_LiveBeginSlice();
void Debugger_LiveEndSlice();
bool Debugger_LiveStop(uint64_t token);
bool Debugger_LiveCheckpointStop(uint64_t token);
bool Debugger_LiveResume(uint64_t token);
bool Debugger_LiveEffectiveStopped();
bool Debugger_LiveOwnsStop(uint64_t token);
void Debugger_LivePhaseCompleted(const DebuggerStopEvent &event);
void Debugger_LiveError();
bool Debugger_LiveGenuineStop();
const char *Debugger_LiveStopReason();
uint64_t Debugger_LiveStopStarted();
uint64_t Debugger_LiveStopFinished();
bool Debugger_LuaRunScriptInStoppedState(const char *script_path);

#endif

#endif

#if C_DEBUG_LUA
bool Debugger_LuaCheckpointOwnerMustDispose(uint64_t token);
bool Debugger_LuaCheckpointPoisoned(uint64_t token);
bool Debugger_LuaCheckpointDrainPending(uint64_t token);
#endif

#if C_DEBUG && C_DEBUG_LUA
struct DebuggerPredicateReceipt {
    uint64_t sequence=0,id=0,hits=0;
    uint16_t cs=0;uint32_t ip=0;
    char disposition[16]={},diagnostic[241]={};
};
struct DebuggerPredicateSummary {
    uint64_t sequence=0,evaluated=0,suppressed=0,propagated=0,failed=0;
    bool overflow=false,last_valid=false,terminal_valid=false;
    DebuggerPredicateReceipt last,terminal;
};
const DebuggerPredicateSummary &Debugger_PredicateSummary();
#endif

#if C_DEBUG && C_DEBUG_LUA
bool Debugger_LuaPrepareRestore();
// Ordinary detach must not retire a live evaluator or persistent state.
bool Debugger_LuaSessionCanDetach();
void Debugger_PredicateResetForRestore();
#endif

#if C_DEBUG && C_DEBUG_LUA
// Native Scope departure: data-only, including exception unwind.
void Debugger_ExecutionOwnerDeparting(uint64_t token);
// Settle native state borrowers before their exact machine frame disappears.
void Debugger_StateOwnerDeparting(uint64_t token);
#endif
