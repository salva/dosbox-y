# Independent processor-lock preparation adjudication

## Verdict

**Accept the bounded NONLIVE preparation compatibility gate** for the exact combined
candidate in `docs/ghidra-lock-preparation-handoff.md` / owner
`record:///status.md?card=card-t-c-e-a&v=17`. This closes no startup/runtime/WP5–6
gate for [[card:card-t-c-e]]. No author repair performed. F1/F2 acceptance in reviewer
statusv2 and commit `11cb3a0d1` remains applicable to unchanged admission primitives;
those negatives also pass on this new combined input.

Precreating coordination metadata before the manifest is compatible with the
existing **AT-USE** code/dependency/config inventory contract. It is not necessary
to invent continuous transient-byte immutability: real stock locking writes PID
while held and restores empty content only on success. No ignore/rebaseline is
needed. Any AT-USE check overlapping a held lock or failure residue still refuses.
This is safe refusal, not a promise of concurrent availability or full startup success.

## Exact combined SHA256s

Paths under `tests/ghidra/stock-intake/`, independently verified by
`proc-4533c43df0a3` against owner handoff:

```
cf8c9b628824deb601bf3e3388ce11695ab96cca5365f14d5230f761cf0033a5 admission.py
da36a0d58892ddfb75fd3ff731393e0a71450042d11b67505b9a0bcb9cbbdfe0 admission_verify.py
855cf85ae6ae3583831e454f4c4fb19a90ec67f46bde25c89ee627d4dd7937ff prepare_reviewed.py
85ee0ca7246dd115cd30ffbc0693f14ea33f5232b6d2fd4c7efea81b973c8153 test_admission.py
20323cf94eb04a40083a59a99f4747aa47e5922a5cf719f93671cae5d14c6b3d test_inventory.py
f1460165cef43ff65910a8b357dd24d54f2d3aa5b0291539a326a7df8234a433 LayoutInventoryProbe.java
b9025e06d6aa89ab44d80e671eb5a5c1158521beb8061e5240729806757a532b LockInventoryProbe.java
b7b69ce9fe681ddf6b9428a4ccb7633071b159e0c0fa91cde532fd1f9d422ba1 DebuggerStartupWitness.java
024681abd4b42cf2e8004709372be36c0bb4730a1f1c222cfe3a583388f240f9 debugger_supervisor.py
```

Preparation diff is only exclusive adjacent empty lock creation, chmod0644, before
final manifest and either output branch. Existing locks refuse rather than being
silently truncated/adopted. Nonregular SLA refuses. `--nonpublishing` still exits
before descriptor.pending/chmod/rename. Startup harness diff adds initial and
prepublication installed-interpreter inventory checks, actual Java home and loaded
JAR identity checks, removes uncertainty window diagnostics, and supplies descriptor
argument; compile/source review only here, **not startup acceptance**.

## Independent source and primitive verification

Fresh reviewer-owned
`work:///cards/card-t-c-e-d/shell/independent-lock-01/` reconstructs from pinned
review package/original offline artifacts and zero-live-final artifact identities,
not author lock-fix-01 or any uncertain target. `proc-659280906fc0` preparation exit0;
full output `work:///cards/card-t-c-e-d/processes/proc-659280906fc0/stdout.log`.
Review descriptor80eda059001d133e4f923569e50bf25a081802be56a080deb0cc7e42187ff85c,
reviewed manifests, original hashes and exact offline pip freeze checked by preparation.

`proc-a9aad7dd123c` independently hashed/read private installed source/JAR:
- SoftwareModeling-src.zip `b5e711ec47a280a62a406e38d1bcbe8349d1d42f93cb04df3a5ee2205220b697`
- SoftwareModeling.jar `9bf753732d1bee51d0be655cbbfb55095a21b4d4ff9ddc965ee5c4c57faf50df`
- SleighLanguageFile.java member `8a71d1ad2cde8e556bb77869372cbb9c42fa68cfe4ee2f6a96511a432e1ccc7f`
- SleighLanguage.java member `af4eec892225b154d7eef02100305a8958f29b65ecab6e5aa31c3fab96a5a0f7`

Source capture: `work:///cards/card-t-c-e-d/processes/proc-a9aad7dd123c/stdout.log`.
Discovery97–140 / tryCreateLockFile540–550 use rw creation without truncation,
chmod or unlink. withLock253–301 takes exclusive byte-range lock, writes PID, calls
callback then truncates0 only after successful return. Exceptions skip truncation;
close releases channel/OS lock, not pathname. SleighLanguage150–180 locks before
freshness/compilation, even when no compilation needed. Compiling may change SLA
and must continue to fail immutable checks. No configurable installed relocation
was demonstrated; no alternate production route invented.

`proc-fb2fe572a688` independently compiled and ran exact LockInventoryProbe against
private pinned JDK/JAR/classpath: create empty, discovery preserves existing content,
held current PID, success zero/same inode, failing callback PID residue, independent
later acquisition zero, deliberate fixture unlink then recreation all PASS. Tiny
probe fixture only; no language load or Application initialization. This corroborates
source semantics without recreating forbidden target behavior.

## Combined checks and identities

Same `proc-fb2fe572a688` exit0:
- admission5 + inventory5 = **10 tests, no skips**; real offline Python+mcp receipt,
  ldd, Java schema and installed catalog222/16; final full inventory.
- Reviewer `review_inventory_checks.py`: code/dependency/config content, full
  add/remove/mode/link, output overlap/noncanonical negatives; F1 alternate-base
  refusal, F2 manifest self-change refusal, injected post-phase config refusal and
  restored full inventory all PASS. Existing whitespace/initial mismatch/document
  negatives in inventory tests pass; external mutable receipt self-change remains
  intentionally outside immutable inputs, not an inventory exemption.
- Every one of **138** copied SLAs has an empty **regular0644** adjacent lock with
  exact full type/mode/empty SHA256 record in original prepared manifest. Actual
  content/PID, chmod0600, unlink and symlink replacement negatives refuse. Tests
  restore contents/mode; final full inventory passes. No inode identity contract
  added: unlink/recreation restored to identical bytes/type/mode is not historical
  tamper detection, and is not claimed as such.

Private plan SHA256 `0641681f4a2cb1903cf434f4a7035a79af1f19dd2ff15c36c73d5b5c6e76f3e4`;
encoded manifest SHA256 `ccb618f278b020840a29a58e28973ee52c62facb8ba35407b190f9c815eae1ae`.
Plan writable; pending/live descriptor absent. New path-dependent identities, not
owner plan e66881485f2e5e553c40a29b47ae51af3b07db255f3ac4a35f0410ce3d14d010.

## Limits / handoff

No immutable code/dependency/config input is excluded or rebaselined. Normal
successful lock operation restores the inventoried metadata at its boundary;
nonempty residue, missing/mode/link changes and SLA compilation remain refusals.
No hostile writer isolation, all-ldefs resolution, no-compilation guarantee, full
Application startup or live-client proof follows. Existing output placement and
F1/F2 analysis remains as documented in the prior independent review. Pinned source
and primitive tests cannot prove every startup branch or identify any prior delta.

Exact unit10 changed member and startup02/other prior uncertain effects remain
unresolved. No startup02/unit10/candidate02/unit03/unit06/F8 targets/resources/logs
were read/probed/reused/reconciled/cleaned. No GUI, Application startup, X server,
bridge transport, Lua/DOSBox/native unit or live descriptor publication occurred.
Offline JVM/Python processes completed; three reviewer diagnostic roots remain
retained, no application/channel closure or shared cleanup claim. Parent owns any
separate finite startup/runtime activation and remaining strict WP5–6 obligations.
