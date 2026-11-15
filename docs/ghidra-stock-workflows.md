# Stock upstream workflow qualification (bounded, not DOSBox acceptance)

This is author qualification for [[card:card-t-b]], not independent acceptance,
legal/distribution approval, or all-tool functional coverage. Exhaustive live
inventory: [tool dispositions](ghidra-stock-tool-dispositions.md). Raw root **R**:
`work:///cards/card-t-b/shell/stock-workflows`. Each phase has exact
`catalog.json` (complete schemas), `initialize.json`, `calls.json` (arguments,
results, errors) and, except initial/default runs, `plan.json`.

## Exact inputs

Unmodified unified upstream `5f6c416ffe973e834644609aff1a2f7f1b93668e`;
`R/source-refresh.json` compares every tracked file with Git HEAD blobs and has
no mismatches. Installed executable is **outside checkout**:
`/tmp/card-t-a-stock-ms2ci3/installed/bin/bridge-mcp-ghidra`. Intake identities,
manifest and inherited official Ghidra12.2 source
`8ca9077040cc43cd790babcfccf19475622a3e9a`, Temurin25.0.5+8 and build qualifications
remain [intake](ghidra-stock-intake.md), [[card:card-t-a]] accepted status v1.
No repin, upstream patch, substitute bridge or DOSBox changes.

Owned external **B** `/tmp/card-t-b-stock-ksqSsc` holds project `files/intake.gpr`
and `.rep`, fixtures and owned preferences. It started as a copy of intake with
`tiny`; this leaf added probe.com, second.com, answer32.bin, calls32.bin. These
are raw BinaryLoader static files, not DOS execution or MZ-loader qualification.
Fixture bytes: probe=`b82a00c3`+`STOCK-OWNED\0`+49 zero bytes;
second=`b80700c3`+`SECOND-OWNED\0`+48 zero bytes;
answer32=`b82a000000c3`+58 zero bytes;
calls32=`e801000000c3b82a000000c3`+`CALLGRAPH-OWNED\0`+40 zero bytes.
16-bit language is exactly `x86:LE:16:Real Mode`; 32-bit `x86:LE:32:default`.

## Observed workflow matrix

| Area | Actual evidence and limitation |
|---|---|
| Discovery/routing | Initial catalog207; lazy69 backend registrations plus bridge helpers; load all adds130. GUI catalog222, endpoints216 vs headless201. `gui-catalog` list_instances proves GUI PID159136, no project, UDS and TCP8089. All GUI debugger tools explicitly untested, not assumed disabled by external-proxy flag. |
| URL versus UDS | Original headless bridge selects UDS PID157540 despite URL. `tcp/calls.json#1` with **GHIDRA_MCP_PIN_URL=1** proves active-tcp URL18981, same PID/project path while GUI is also live; #2 returns distinct second.com metadata. PIN_URL is ordinary stock policy, no patch. Source discovery.py documents URL otherwise loses to local discovery. |
| Program/function | Initial explicit program routing and missing-selector refusal; two COM metadata results differ; function pagination offsets0/1; disassemble, create, decompile/Pcode. `phase6#6` renamed function returns0x2a, ushort signature and durable plate after save/release/reopen. |
| Nonempty callgraph | `phase7`: calls32 main CALLs function at6; get_functions reports callee_count1 and reverse caller, xrefs and callgraph. Not just empty endpoint success. |
| Strings/imports/exports/symbols | Initial imports/exports empty on raw owned fixture, not PE/import semantic qualification. `final-readback#3` string at0xc=`CALLGRAPH-OWNED`; #2 defined data lists owned_text label/string and OwnedPair at0x10. `list_program_items(kind=symbols)` failed: unsupported kind; not suppressed. General symbol operations beyond label/rename are untested. |
| Xref/dataflow | `phase5#2–3` actual DATA reference to4 and one returned xref; `phase3#7` bounded Pcode dataflow. Advanced analyses remain individually untested. |
| Datatypes/overlays | `phase3` enum ANSWER42,size2; OwnedPair(word value); application at0x10; owned_overlay bytes11223344. Save/close released_cache/reopen and enum/layout/read_memory readbacks; final defined data confirms persisted type application. |
| Mutations | Distinct plate, label, bookmark, enum/struct/application, overlay, signature, EOL batch, rename. Phase3 malformed batch refused; phase4 list-form batch persisted EOL at5. Phase6 rename uses normal enforced GetOwnedConstantAnswer (no policy weakening), readback signature retains ushort. Label durability also visible final-readback data_items. |
| Analysis | phase5 run_analysis success1529ms/new_functions0; status analyzed=true/not running. configure_analyzer ASCII Strings failed despite list_analyzers listing that exact name: no setting change proved. Source conflict retained; not corrected by guessing another spelling. |
| Lifecycle | Live imports answer32/calls32, explicit opens and selectors; repeated save/close returns released_cache=true, reopen and exact mutation readbacks. Not different-process reopen or repository checkin qualification. |
| Cross-program | phase5#9 distinguishes probe.com16 and answer32.bin32: two instructions each, similarity0.4775, MOV operand difference and common RET. |
| Pcode emulation | phase3 16-bit FAILS offset0x7fff0000 beyond0x10ffef even with caller SS/SP supplied. EmulationService unconditionally allocates default-space stack0x7fff0000 before those registers, uses ESP/EBP and sentinel deadbeef. No safe client setting demonstrated for this 16-bit contract. phase6#7/#8 exactly equal deterministic 32-bit results:2 steps, max8, EAX0x2a, return/deadbeef. This is NOT a repair or substitute acceptance for 16-bit. |
| Safety/refusals | scripts0: inline refusal observed, other script entries policy-disabled but uncalled. `phase7#13` outside-root import /etc/hosts refused. server_status disconnected/credentials false; repositories refused not connected. No credentials, remote repository or auth-negative qualification; do not claim authentication from local loopback success. |

## Reproduction and source scope

`tests/ghidra/stock-intake/workflows.py` uses the installed MCP Python client and
absolute WORKFLOW_BRIDGE; WORKFLOW_ROOT holds external-root.txt and explicit
plan.json. It refuses existing calls.json rather than overwriting or replaying
mutations. Set WORKFLOW_URL, WORKFLOW_PROJECT (empty for GUI), WORKFLOW_RUNTIME
(gui-run for GUI), optionally GHIDRA_MCP_PIN_URL=1. Environment enforces
selectors1, debugger proxies0, scripts0 and B/files root. Plans in
`tests/ghidra/stock-intake/plans` preserve exact historical request sequences,
including bad inputs: replace literal `${OWNED_ROOT}` before use. They are NOT an
idempotent aggregate suite: use fresh owned project and honor prerequisites.
Initial probe was exploratory and phase2 accidentally replayed its default after
a generator TypeError; preserve R/phase2, not use it as a success recipe.

Headless launch: JDK25 java -Xmx2g -Duser.home=B/home -Dghidra.home=E/consumer,
classpath consumer/Ghidra jars, main
`com.xebyte.headless.GhidraMCPHeadlessServer --bind 127.0.0.1 --port 18981 --project B/files/intake.gpr`;
XDG_RUNTIME_DIR=B/run, root B/files, scripts0. See launch tool process
`proc-f1d10aede627` for complete runtime output. GUI uses stock support/launch.sh
foreground GhidraRun with owned clean home, same scripts/root policy and
B/gui-run. Normal stock frontend activates Utility plugin without manually
editing XML. Local extracted libXi/libXrender/libXtst dependencies and Xvfb
were required; bad owned FrontEndTool.xml without ICON previously caused NPE,
not upstream failure. No debugger launch/step/resume, script, external target,
DuneII or DOSBox effects were invoked.

Regenerate matrix:
`python3 tests/ghidra/stock-intake/dispositions.py R docs/ghidra-stock-tool-dispositions.md`.
Every catalog row is represented, GUI independently (429 scope rows). `invoked`
and `isError=false` alone never imply verified or persistence. Exact schemas and
raw results remain in R, not duplicated as large committed goldens. Representative
reviewed claims are deliberately bounded; untested tools are not acceptance gaps
hidden as success. GUI-only:15 debugger tools, prompt_policy, tool_goto_address,
tool_running_tools; headless-only:close/create/delete/list_projects.

## Provenance, failures, effects and handoff

R/qualification-bundle/licenses contains upstream Apache LICENSE/NOTICE and
Ghidra-LICENSE, copied from intake alongside pyproject.toml. Upstream Java ZIP
still lacks notices; bundle accompanies qualification, not a license audit or
redistribution approval. Backend hatchling is declared in pyproject.toml, but
isolated build resolved version is not recoverable from retained installed runtime
metadata or available isolated build directory. This provenance gap stays OPEN;
remedy is separately recorded clean build with backend version receipt, not
inventing historical provenance. No additional dependency installation fixes it
retrospectively.

Preserved failures: wrong headless option/import parsing and Real Mode spelling;
initial dict/list schema refusals; phase2 generator/replay; malformed batch;
16-bit emulation; boolean strict_mode rename refusal; analyzer conflict;
unsupported symbols kind; disconnected repositories. Earlier intake Java PATH,
project-open/default-home failures and old package-f1-composed
48ba7df0/tree3df6aad1 receipts remain applicable and unmodified.

GUI PID159136/proc-287a649154ad, headless PID157540/proc-f1d10aede627 and
Xvfb proc-e20f88fede4a were explicitly killed after final readback. Earlier failed
GUI proc-8d23fb74baed also has kill receipt. Owned B and R retained, no deletion.
Ghidra also uses shared /tmp/salva-ghidra and /var/tmp/salva-ghidra despite user.home;
not inventoried/cleaned, no assertion of exclusive ownership. No unrelated cleanup.
Prior parent UNKNOWN effects (native/GUI/Pause/GDB/Xvfb/socket/archive/publication
obligations recorded in parent status v39) are NOT settled by this leaf's kills.

Parent retains independent reproduction, all DOSBox/same-instance TraceRMI
semantics and final combined acceptance. Minimal source-correctness decisions:
if 16-bit deterministic emulation is a required supported stock guarantee, upstream
must change architecture-aware stack setup (or parent explicitly exclude it);
this leaf does neither. Similarly analyzer configuration cannot be claimed from
its contradictory list/configure results. Stock static workflows remain useful;
qualification reports these defects rather than patching/repinning silently.
