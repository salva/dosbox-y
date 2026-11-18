# Affected review input: installed zero-native qualification

This is an author candidate for [[card:card-t-c-e]], not live acceptance or core combined proof. It does not change installed product bytes or the review-v5 exact 20-input baseline (`c9b70c87c533379e20c61c3cecaf245c0f051f7a`, manifest `80c7227b1cbe3bd47c263d8a020335217a519e5c0d0821f44e9e5561cc33fd94`). The full affected Java comparison is against the manifest-listed `CombinedInstalledWitness.java`, not against another workspace draft. `runtime_replies.py` and `qualifier_checks.py` supply candidate reply validation; neither is in exact20.

## Reproduce offline

Follow `ghidra-routing-replacement-review.md` for exact immutable artifact copies and the baseline reconstruction. In a new allocation, with `b` the verified exact20 source directory, `pin` the pinned descriptor artifact, `c` the fresh canonical combined root, and `src` the exact affected checkout:

```bash
set -euo pipefail
(cd "$b"; sha256sum -c "$src/tests/ghidra/routing-replacement/offline-inputs.sha256")
printf '%s  %s\n' ebc383f6e9d59f049e8791f699a047019f8b7599cd8d79ec016bad4dc28b9c10 "$pin" | sha256sum -c
python3 -B "$b/prepare_reviewed.py" "$pin" "$c" --nonpublishing
(cd "$b"; ROUTING_TEST_MODE=combined ROUTING_TEST_PLAN="$c/offline-plan.json" \
 ADMISSION_TEST_DESCRIPTOR="$c/offline-plan.json" INVENTORY_TEST_PLAN="$c/offline-plan.json" \
 python3 -B -m unittest -v test_routing test_admission test_inventory)
"$c/installed/bin/python" -B "$src/tests/ghidra/stock-intake/prepare_zero_native.py" "$c"
"$c/installed/bin/python" -B "$c/zero-native-inputs/admission_verify.py" --descriptor "$c/zero-native-offline-plan.json"
(cd "$src/tests/ghidra/routing-replacement"; QUALIFIER_TEST_CATALOG="$c/inputs/offline-catalog.json" \
 "$c/installed/bin/python" -B -m unittest -v test_qualifier_process test_qualifier_checks)
```

The new preparer does not overwrite baseline files or publish a descriptor. It adds a separate inventoried source/class root, expressly compiles the candidate Java against the verified baseline classpath, and retains the original inventory. The standalone verifier compares full static schema and installed offline catalog; transport tests use inert children, including the absolute-entry/PID case. `proc-a80dc14d2ab6`: 12 baseline tests and five focused tests passed; `proc-2f1f05d744c3`: final affected offline Phase A passed, plan SHA256 `dc8a8eb78793e5ccace0a77e82ea6c815764974a2884f1502e4ac683e24cc7e8`, five focused tests passed, supervisor refused the nonpublishing descriptor and wrote no receipts. One pinned javac deprecation warning. Initial focused run `proc-69506edbc6bc` omitted the catalog test variable and failed that test; corrected runs supply it.

## Independent review and future run boundary

Review the exact harness, installed reply contracts and closure first. No permission to run follows from this document or from the offline plan. For the future run, compose and independently review the actual guest ingress/admission: new private Docker ID, pinned no-pull image and audited namespace/UID/capability/mount checks from `tests/ghidra/routing-replacement/x_preflight.sh`; exact verified X archive inputs; exact Python, artifacts and classpath available at the actual guest paths. The baseline preparer has pinned absolute artifact-source paths; supply copies at those paths or review a separate change. A copied host plan or relocated venv is not valid. Verify ingress identity, no outer listeners/display/proxies or mounts, no excluded/omitted inputs and bounded nonsecret receipt export. Inert X qualification is not candidate ingress verification. Do not reuse names or offline consumers from author/reviewer runs.

After independent acceptance, compare the new guest plan and manifest at use and publish the **same accepted bytes**, mode 0400, as `$c/zero-native-reviewed-descriptor.json` using an exclusive named file. The reviewed guest entry is:

```bash
"$c/installed/bin/python" -B - "$c/zero-native-reviewed-descriptor.json" <<'PY'
import json, os, sys
p = sys.argv[1]
with open(p) as f:
    d = json.load(f)
exe = d['paths']['python']
os.execve(exe, [exe, '-B', d['paths']['supervisor'], '--descriptor', p], d['environment'])
PY
```

Expected evidence, not results: independently check owner PID/start, actual loopback endpoint/project locator, retained sole registration/provider/tool and empty trace set, five fixture bytes and seed, named wrong selector refusal, one bridge write with MCP readback and retained Java Program confirmation, exact full discovered catalog, then same Program readback after the Java gate. The client closes stdin, waits named exit0 and stdout EOF, records PID/start ticks, and only then lets the JVM consume the one-shot permit and close its retained objects. Check actual EOF/closure receipts, named JVM/Xvfb waits, absence of owned endpoints and final inventory; missing receipts or containment are not normal closure, and no automatic replay. Keep logs/receipts from the one named allocation only; no export of the X authority cookie.

Restrictions: This path deliberately has zero open traces and does not reach native launch. Its marker is causal Program evidence, not a separate causal debugger-context sentinel. Tool roster/debugger status plus retained references are not per-dispatch attribution. Active launcher argv/exe/cwd/environment plus static import do not by themselves attest active console module origin. Review those limits, the installed response shapes, potential save/close interaction, actual module provenance and required guest ingress before authorizing effects. No HTTP attempt census or JDI precondition. Do not run the dormant legacy native branch on this review. Core DURING/guarded WP5–6 and the separate parent fault matrix remain open.
