# Independent NONLIVE inventory adjudication — repaired candidate

## Bounded verdict

**Accept F1/F2 corrections and the affected NONLIVE offline gate on the exact
combined inputs below.** No remaining affected-item finding. This is not full
Application startup, bridge AT-USE-after-startup, descriptor publication, unit10
diagnosis, or WP5–6/runtime acceptance for [[card:card-t-c-e]]. No implementation
repair was made by this reviewer. Original findings and old-input evidence remain
in commit `00160def4` and accepted reviewer status v1; those findings are closed
only for the repaired identities, not erased retrospectively.

Read owner `record:///status.md?card=card-t-c-e-a&v=15` and updated handoff. Owner
reports nine passes; these were not inherited acceptance. Independently reconstructed
fresh private `work:///cards/card-t-c-e-d/shell/independent-fix-01/` from the pinned
reviewed package/original artifacts and historical zero-live-final artifact identities,
not from owner fix01 or any UNKNOWN target. Preparation verifies descriptor
`80eda059001d133e4f923569e50bf25a081802be56a080deb0cc7e42187ff85c`, package manifests,
original artifacts and exact offline pip freeze; four harness classes compile.

## Exact combined inputs

SHA256, paths relative to `tests/ghidra/stock-intake/` (independently matched handoff):

```
cf8c9b628824deb601bf3e3388ce11695ab96cca5365f14d5230f761cf0033a5 admission.py
da36a0d58892ddfb75fd3ff731393e0a71450042d11b67505b9a0bcb9cbbdfe0 admission_verify.py
399601e3b9b391c480771d182a6584745bd16166cd08596b915785bce6fa713b prepare_reviewed.py
85ee0ca7246dd115cd30ffbc0693f14ea33f5232b6d2fd4c7efea81b973c8153 test_admission.py
732367cd72668054581c87be1a70251da1cbcf103a139db6a3f7ce0cf1e38a1c test_inventory.py
f1460165cef43ff65910a8b357dd24d54f2d3aa5b0291539a326a7df8234a433 LayoutInventoryProbe.java
```

Independent writable plan SHA256:
`97448f84f9c2510eaa3041d80c76effafa69827a60b538b583a006e7e31e8c5f`;
canonical encoded manifest SHA256:
`610337108b8ba4ed9c0af14e871632f6ef119a8874dfc0d260fcdd94d2d38eb7`.
New path-dependent identities, not owner plan
`2f9bdcab16bca586e67dc4323e7e858e4aca422e011877bfce139c1aec987e36`.

## Independent verification

- `proc-5c067f2fa362` preparation exit0, nonpublishing only. Full output:
  `work:///cards/card-t-c-e-d/processes/proc-5c067f2fa362/stdout.log`.
- `proc-511099c7f1b8` exit0: all **9** admission/inventory tests pass, no skips,
  with both ADMISSION_TEST_DESCRIPTOR and INVENTORY_TEST_PLAN set to reviewer
  independent-fix-01/offline-plan.json. Real offline Python+mcp import/receipt,
  loader listing, Java schema and installed full catalog222/16 run unchanged and
  in injected-effect trials, with final input inventory checks.
- Same process: independent `review_inventory_checks.py` passes. It reproduces old
  counterexamples with corrected refusal expectations and retains immutable code,
  dependency, config, mode/link/add/remove and output-canonicality/overlap negatives.
  After the last real subprocess, config mutation is still rejected by full inventory;
  external plan manifest replacement now rejects separately. All private mutations
  restored; final full inventory passes. External mutable receipt self-change remains
  intentionally outside immutable inventory, not a new exemption.
- `proc-08b88b7432be` independently compares exact prior private source to current
  source and reconfirms hashes. Diff capture:
  `work:///cards/card-t-c-e-d/processes/proc-08b88b7432be/stdout.log`.

Reproduce on a fresh private nonpublishing reconstruction:
```
ADMISSION_TEST_DESCRIPTOR=<private>/offline-plan.json \
INVENTORY_TEST_PLAN=<private>/offline-plan.json \
 python3 -B -m unittest discover -s tests/ghidra/stock-intake -p 'test_*.py' -v
python3 -B tests/ghidra/stock-intake/review_inventory_checks.py <private>/offline-plan.json
```

## F1 closed: enforced co-location, not alternate-layout support

Shared output validation now rejects project.parent != gates.parent before
subprocesses. Both supervisors therefore use the same base for tmp/cache/settings
on admitted layouts. Alternate project base with immutable tmp refuses; the earlier
minimal counterexample no longer passes. Canonicality and both-direction immutable
overlap checks remain. This deliberately rejects differing layouts rather than
pretending to support them. Combined gates outputs and debugger outer-root logs,
configs and receipts are on the owned outer mutable base on the prepared layout;
project files remain in project, settings FrontEndTool.xml in private settings,
socket ownership in XDG_RUNTIME_DIR. No immutable exclusion introduced.

Ownership-negative fixture change is justified: it now co-locates project/gates
and java_home, then makes gates 0755. It still specifically asserts 'exclusively
owned' refusal, instead of letting the new earlier co-location error accidentally
satisfy a generic refusal. Owner's earlier failed expectation is not a current
passing result, but its cause is addressed without weakening the ownership check.

## F2 closed: initial equality and retained exact bytes

Verifier canonicalizes the document path, retains bytes, parses with duplicate-key
rejection, and requires equality with supplied d **before any subprocess**. After
unchanged existing output/inventory verification it compares exact current bytes
with retained bytes; no reload/rebaseline of manifest. Independent nine-test run
checks initial parsed mismatch with subprocess mock assert_not_called, then actual
offline subprocesses with injected manifest and whitespace-only document changes
both refuse. Reviewer separately reproduces manifest replacement after catalog.
Thus both semantic manifest drift and byte-only drift persistently present at the
final comparison are detected. It is not hostile-writer isolation, transient-change
detection, or an atomic seal across later publication/startup. No such stronger
claim is accepted. Missing/deleted document fails rather than reporting success.

## Preserved settled evidence / remaining startup limit

No validation weakening: exact source diff adds co-location and document checks;
full deterministic sorted added/removed/changed identities still include SHA256,
full mode and symlink target, with no ignored cache/code/dependency/config. Existing
refusals, environment and ownership checks are preserved. Nonpublishing preparation
is unchanged; reviewer again asserts writable offline plan and absence of pending
or live descriptor. No publication branch ran.

Earlier independent exact source audit (`proc-3ec809d88e92`) and constructor-only
probe (`proc-132d1194c12a`) retain their narrow applicability: layout/probe code and
pinned consumer/JDK inputs did not change. They established private settings/cache/tmp
and no immutable constructor mutation, **not Application initialization**. No need to
rerun a GUI or transport to adjudicate these two offline corrections. Prior inventory
negative claims were rerun on current inputs rather than inherited wholesale.

Exact unit10 changed member remains **unknown**. No prohibited UNKNOWN target,
resource or log was accessed. No startup, bridge transport, X server, Lua/DOSBox,
native unit or immutable live descriptor was run/published. Offline subprocesses
completed; both reviewer private roots remain retained. This is no application/channel
closure claim, cleanup or settlement of any inherited UNKNOWN. Parent retains the
separate fresh startup-replica decision and all strict actual-supervisor, loaded
identity and original finite WP5–6/runtime gates. Full startup mutation correction
is not proven by this accepted offline gate.
