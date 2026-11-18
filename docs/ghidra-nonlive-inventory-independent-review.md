# Independent NONLIVE inventory adjudication

## Verdict and applicability

Accept the path-diff instrumentation and the **tested, co-located private offline
composition only**. Do not accept general phase-composition/output-root coverage or
full startup correction yet. This is review of [[card:card-t-c-e-a]]'s candidate for
[[card:card-t-c-e]], not WP5–6, runtime admission, diagnosis of unit10, or permission
to publish/launch anything. No candidate repair was made.

Independent effects live solely in
`work:///cards/card-t-c-e-d/shell/independent-nonlive-01/`. Preparation reconstructed
from the pinned review package/manifests, original retained offline artifacts and
historical zero-live-final descriptor's artifact identities, not author private02
or any UNKNOWN target. The preparation verified review descriptor
`80eda059001d133e4f923569e50bf25a081802be56a080deb0cc7e42187ff85c`, all three package
manifests, original artifact hashes and exact pip freeze before compilation.
No GUI/Application initialization, X server, bridge transport, Lua, DOSBox or native
unit ran. No live descriptor was published. Short-lived offline Python/JVM commands
completed. Private files remain retained; no shared cleanup or UNKNOWN closure is
claimed. Original owner v14 remains the authority for historical resource accounting.

## Exact reviewed inputs

SHA256, paths relative to `tests/ghidra/stock-intake/`:

```
677004b95f9edec588c74d25ded46f4d6bfca91875c0669d1c120863343aaf3b admission.py
2068b9826ccae36288f6a5cf41e7e01780f30f0f6e24e7fdc62af6bb28eba9e0 admission_verify.py
399601e3b9b391c480771d182a6584745bd16166cd08596b915785bce6fa713b prepare_reviewed.py
8966003b777cc329470e76f791d5eae39f2da1a4a1dc2dba1b41f552ecbfb300 test_inventory.py
9bc9a3750376cc3464beb6f8ed7c59dda8bd21c1eca9a995d06713a8482c0545 test_admission.py
f1460165cef43ff65910a8b357dd24d54f2d3aa5b0291539a326a7df8234a433 LayoutInventoryProbe.java
96e9c68cf29335d6b8a50cb16d945886d2a59f22c276545bb107771a6bd72bc6 admission_bridge.py
efc86428fb32a26133b144037d50d270540dc71f74ce753ae8af1b9920b40526 admission_supervisor.py
bcd84349dcec4e4bf054ce8c37f1a097aced1e07ba619d552b4dad893152987e debugger_supervisor.py
c5f0f06e9b8abf958e5ba603107231d1b4017c031d886b776bc76905414521eb CombinedInstalledWitness.java
5c017689f379dfe19354f2ca12952f0968c59ac2d148ef3ca3bf6c6ef660b6c5 DebuggerStartupWitness.java
25df50ae518a5a24e7f472fc175d34b81f21f1cfb8f6cf25674d9fc84fa367df AdmissionCatalog.java
9603c28a5dc9883391694f9d95c2f88dc3fffd504dd8acf507b95ea5e23f748a admission_catalog.py
```

Independent writable offline plan SHA256:
`ee20c2b1f9db3ba006864385131d972058ce0e18c1e1ee301b4fd00ce60a7927`;
canonical encoded manifest SHA256:
`976ca55ba3d90855adcd161f9da27fc9a05204a7c3bf2a81d63a58382d296522`.
These are new path-dependent identities, not the author's private02 identities or
inherited acceptance. The ordinary `descriptor.pending` and `descriptor-v2.json`
were absent; offline-plan remained writable. Static branch inspection confirms
`--nonpublishing` exits before pending creation/chmod/rename.

## Independent checks and findings

- `proc-4b2f916f4334` preparation exit0. Complete captured output:
  `work:///cards/card-t-c-e-d/processes/proc-4b2f916f4334/stdout.log`.
- `proc-a3dd93b3ce7d`: all seven existing admission/inventory tests passed, no skips;
  real standalone offline Python import/receipt, ldd, Java schema, installed
  catalog **222 tools/16 debugger endpoints**, and final inventory passed.
- `proc-65b7d03cc335`: `review_inventory_checks.py` exit0. Independent exact-path
  negatives rejected parser code, installed package dependency and session config
  content changes. Added/removed/mode/dangling-symlink identities and sorted diff
  categories verified; symlink-directory identity does not traverse target trees.
  Ancestor/descendant overlap, noncanonical `..`, symlinked output spellings refused.
  Real offline phases with an injected post-last-subprocess config write refused at
  final inventory validation. All immutable bytes restored and verified.
- Inventory has no ignored cache/code/dependency/config subtree. An input-side cache
  addition is rejected by the delivered test. External mutable receipt self-change
  does not affect inventory, **as intended**; actual Python receipt mismatches are
  rejected by existing receipt-content tests. Do not confuse receipt mutability
  with permission to exempt immutable inputs.

### F1 — Medium: debugger output base differs from validated base

`admission.py:verify_output_roots` derives tmp/cache/settings from **gates.parent**.
`debugger_supervisor.py:8,13–16` and `DebuggerStartupWitness.java` instead use
**project.parent** for those directories, logs, generated config and receipts.
No enforced co-location invariant exists. Independent minimal counterexample sets
project to `<other>/project`, roots to `<other>/tmp`, and gates elsewhere: the output
validator accepts even though debugger Java's planned tmp is immutable. Current
prepared plan co-locates them, so this does **not** invalidate its offline pass or
establish the unknown unit10 mutation. It does reject the general output-placement
claim. Implementation owner should use the same output-owner derivation or enforce
the co-location contract and test alternate layouts; review did not author a fix.
The combined supervisor uses gates.parent and matches the validator for these three
roots. Debugger's additional outer-root receipts/logs also need explicit ownership
analysis if differing layouts are supported.

### F2 — Qualification: external plan/manifest self-change is not sealed

The phase verifier retains `d` in memory; final validation re-inventories against
that old object, not the external descriptor/plan bytes. After the last real
subprocess, the review replaced the writable plan with a different manifest digest;
`admission_verify.verify(d, plan)` returned successfully. Restored the plan exactly.
This is a demonstrated limit, not proof that stock offline tools modify the plan.
The diagnostic plan deliberately is writable and outside immutable roots. Therefore
accept offline input-tree immutability, **not** descriptor/manifest self-integrity
or publication safety from this check. A live handoff needs the owner to define and
verify the exact consumed descriptor identity across phases (or explicitly justify
an external sealing mechanism). The CLI's final path hash alone is not comparison
with its initial bytes. No live admission was attempted here.

## Full composition analysis and remaining startup qualification

Independent exact private installed Utility/Project source audit
(`proc-3ec809d88e92`) confirms application.cachedir/settingsdir properties,
java.io.tmpdir, and FrontEndTool's TOOL_FILE under Application settings. Constructor
run `proc-132d1194c12a` uses independent classes and actual private JDK/classpath;
it reported settings/cache/temp under private settings/cache/tmp and full immutable
inventory unchanged. This is **constructor-only**, not Application startup.

Combined harness sends application/script logs, generated Debugger config and
ready/go/abort/closure receipts to gates; debugger harness sends analogous writes to
its outer root. FrontEndTool.xml goes under settings, projects under project;
Python checks use -B and PYTHONDONTWRITEBYTECODE. Harness socket parent comes from
owned XDG_RUNTIME_DIR; this review has not exercised transport/socket writes.
All installed code, dependencies, JDK, consumer, config/session, harness/classes,
loader extraction, catalogs and original artifacts remain inventoried. None was
reclassified as disposable to obtain a pass.

The exact unit10 changed member remains **unknown**; no refused target/log was
opened. Offline/catalog/constructor proof cannot establish all Application startup
branches or actual bridge AT-USE behavior after startup. Static review confirms
`admission_bridge.py` loads and verifies before importing/starting the bridge; a real
post-startup AT-USE pass remains untested. Hand F1 and F2 to the implementation owner
through parent. Parent retains any later fresh startup-replica decision and all
strict live/WP5–6 gates. All prior UNKNOWNs persist untouched.
