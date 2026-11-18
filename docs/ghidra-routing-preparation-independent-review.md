# Independent NONLIVE routing preparation review

## Bounded verdict

Accept the routing/config/catalog **preparation gate only** on the twelve exact
hashes below for [[card:card-t-c-e]]. No affected offline finding remains. This is
not acceptance of live reply identities, semantic read success, normal active-client
closure, startup or WP5–6. Prior `719cc50a6` accepted lock preparation, not routing.
No candidate repair authored. Owner input: `docs/ghidra-routing-preparation-handoff.md`
and `record:///status.md?card=card-t-c-e-a&v=19` (including its correction of stale
'list_project_files absent' prose). Read AGENTS.md; TODO.md search had no Ghidra/WP5/6
matches. No provider switch or bypass used.

## Exact inputs

`proc-d711cfaba9e6` independently matches handoff SHA256s under tests/ghidra/stock-intake:
```
cf8c9b628824deb601bf3e3388ce11695ab96cca5365f14d5230f761cf0033a5 admission.py
da36a0d58892ddfb75fd3ff731393e0a71450042d11b67505b9a0bcb9cbbdfe0 admission_verify.py
02eeb7066b3573a507bd9a5d595be53b75192690ed463b4a631a9c3cd5057484 prepare_reviewed.py
85ee0ca7246dd115cd30ffbc0693f14ea33f5232b6d2fd4c7efea81b973c8153 test_admission.py
20323cf94eb04a40083a59a99f4747aa47e5922a5cf719f93671cae5d14c6b3d test_inventory.py
f1460165cef43ff65910a8b357dd24d54f2d3aa5b0291539a326a7df8234a433 LayoutInventoryProbe.java
b9025e06d6aa89ab44d80e671eb5a5c1158521beb8061e5240729806757a532b LockInventoryProbe.java
b7b69ce9fe681ddf6b9428a4ccb7633071b159e0c0fa91cde532fd1f9d422ba1 DebuggerStartupWitness.java
399b592d277047538f5642fcb6e1308f9c537842590d336761bb29cfacf37f2f debugger_supervisor.py
737db21a685161ba88caf749fafb405f5c3c51165f14247cc460d8e9dd905835 admission_bridge.py
2bb6d5403fc006edb0eaad70a8b7279fac14851d390b74d6ffa6240754e203e6 routing_checks.py
c8e7da19cb7954ea00f2e1ddc77efabd2dbe587e6ea211d31d2329d6f2d3b216 test_routing.py
```

Fresh wholly reviewer-owned NONPUBLISHING reconstructions derive from independently
verified pinned package/original offline artifacts and zero-live-final descriptor
artifact identities, not any uncertain runtime root:
- `work:///cards/card-t-c-e-d/shell/independent-routing-01/`, qualifier;
  preparation `proc-9903364dc649` exit0; plan SHA256
  `4edd20527e7f78b62c9f4aefbfde52308e154afaa30778202c33915d51557cfa`,
  encoded manifest `b2ca4b37b451e61b7d3ad6535a5009edc5f3707a2dccccdd5aa253939b015fbf`.
- `work:///cards/card-t-c-e-d/shell/independent-routing-combined-01/`, default;
  preparation and full input validation `proc-6b6e6f3c27c0` exit0; plan
  `2ef9dcaba3a6d945a23d039edb6a699c248e04f1a3afafacb59697339eb68c2b`,
  encoded manifest `f15c9892b16833f9613c5531b280b0dad35e8f14e09083225bb4fd5588a17fc4`.
Both preparation runs verify original review/manifests/artifacts/pip freeze and
compile harness using pinned private JDK. No publishing branch executed.

## Source-grounded comparison and checks

Source diff against reviewer independent-lock-01 shows no admission/schema change:
preparer adds --qualifier option, copies routing_checks.py and writes routing.json
before final manifest. Default config is combined, qualifier debugger-only.
DebuggerStartupWitness creates debugger-only; CombinedInstalledWitness creates
combined. Qualifier supervisor rejects wrong config before verify/subprocess effects.
Bridge first performs full inventory validation then reads inventoried routing.json
and passes explicit --project. Installed cli.py558–565 supports this exact selector
and refuses blank. Actual prepared env retains PIN_URL1 and explicit loopback8089;
installed discovery.py documents PIN_URL restricting selection to configured URL,
with nonunique project matches remaining disconnected, not fallback success.

`proc-8e4f0be254db` exit0: **12 tests, no skips** (routing2, admission5, inventory5).
Real offline Python+mcp receipt, ldd, Java schema and installed catalog222/16 pass,
with final inventory; then independent review_inventory_checks.py passes code,
dependency/config mutations, full diff/mode/link/add/remove and canonical/overlap
negatives, F1 mismatch, F2 manifest change and injected final config change. All
mutations restored and full inventory passes. Lock tests unchanged and rerun.

Supervisor source now calls load_tool_group(all), checks isError, lists catalog and
requires222 unique names plus list_instances/get_project_info/debugger_status
**before** any application calls. It no longer tries missing dynamic reads before
catalog check. Installed static_tools.py314–349 accepts all; disconnected branch
returns JSON {error:...} without necessarily setting MCP isError. Independent AST
extraction of that exact async function with empty schema reproduces this JSON
error without transport (`proc-d3189b22fb67`). Requiring the actual advertised full
catalog is the corrective fail-closed prerequisite, not assuming !isError means
connected. Offline catalog indeed contains list_project_files: old disconnected
absence is not an unsupported endpoint. get_project_info is a supported alternative,
not a product/tool rename or repair.

Independent negatives in same process: disconnected small catalog,221 names,
duplicate and same222 required-name substitution all refuse. Actual routing.json
change debugger-only -> combined is rejected by full inventory with exact path;
restored immediately. Inert bridge-entry execution (real entry, fake admission and
CLI, isolated receipt only) confirms explicit argv debugger-only. Initial recorder
check failed because runpy restores sys.argv on return, despite callback printing
correct argv; this was a reviewer test error, not candidate failure. Corrected
callback-time capture `proc-797ee836c0a6` passes, checks PIN_URL/loopback and final
restored inventory. No bridge CLI or discovery/transport was executed. Default
combined reconstruction independently confirms combined config in full manifest;
qualifier/combined mismatch negatives pass in routing tests.

## Acceptance limits / remaining runtime proof

Catalog completeness does not prove returned reads are semantically successful or
routed to the intended instance. Post-catalog application results still check only
isError; JSON error payloads, actual project identity and debugger identity require
real reply adjudication before any runtime success claim. This limitation is not
silently accepted as proof of routing: the bounded candidate explicitly claims only
prerequisites and leaves runtime reply identity outstanding. No live read result or
normal closure accepted here. Later runtime owner must not equate BRIDGE_COMPLETE
wording/'returned' with semantically verified project/debugger identity.

Prior F1/F2 and lock acceptance remain bounded to unchanged primitives and prior
source evidence; current combined regressions pass but don't erase old failures.
Owner's failed schema extension and false endpoint-absence test remain failures of
their exact inputs. Prior active-qualified-01 selector mismatch/UNKNOWN, cf7343deb,
unit10 and all older UNKNOWN accounting remain unresolved, not diagnosed by this
review. Exact unit10 changed member remains unknown.

No Application/GUI/startup, X server, bridge transport, native/Lua/DOSBox or immutable
live descriptor occurred. No active-qualified-01/cf7343deb/unit10/unit06/F8/candidate02/
03 UNKNOWN target/resource/log inspection, reuse, cleanup, reconciliation or replay.
Offline subprocesses completed. Five reviewer diagnostic roots remain retained
(three prior plus two here), with tiny inert review receipts under qualifier root;
no application/channel closure or shared cleanup claim. Parent retains separate
finite runtime decision, actual supervisor/loaded identities, reply identity routing,
normal active-client closure and full SAME-instance WP5–6 proof.

Primary captures, where needed:
- `work:///cards/card-t-c-e-d/processes/proc-9903364dc649/stdout.log`
- `work:///cards/card-t-c-e-d/processes/proc-d711cfaba9e6/stdout.log`
- `work:///cards/card-t-c-e-d/processes/proc-797ee836c0a6/stdout.log`
- `work:///cards/card-t-c-e-d/processes/proc-6b6e6f3c27c0/stdout.log`
