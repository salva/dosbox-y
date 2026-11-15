# Pinned stock Ghidra MCP intake (WP0–WP2)

This is author intake evidence, not DOSBox or all-tool semantic acceptance. No product source changed. Parent [[card:card-t]] owns later qualification.

## Exact input and reproduction

Evidence/build root (`S`): `work:///cards/card-t-a/shell/stock-intake` (native `/work/dosbox-y/.saivage/work/cards/card-t-a/shell/stock-intake`). Separate external consumer (`E`): `/tmp/card-t-a-stock-ms2ci3`, retained, not automatically durable. `S/external-root.txt` selects it. Preserve both roots for subsequent consumers; neither is a published release.

* bethington/ghidra-mcp `5f6c416ffe973e834644609aff1a2f7f1b93668e`, unified Java/Python in `S/upstream`. `source-manifest.json` hashes every tracked file against Git blobs. Final mismatch list empty. Initial checkout CRLF conversions and archive normalization affected Windows scripts; two Pester files were subsequently restored byte-for-byte from HEAD. Build-consumed Java/Python/Gradle files already matched blobs; no maintained fork, overlays or restricted bridge.
* Stock distribution copied from `work:///cards/card-r-a/shell/mz-stock/ghidra_12.2_PUBLIC` into `S/consumer`, then E/consumer. Its application.properties records 12.2, source `8ca9077040cc43cd790babcfccf19475622a3e9a`, bin `f8282ebbe9ea7a680df9c32c70f844e38f175eb1`, ext-u `ab6d49a83769bb210e93abee2e4439fbfd1c9414`. Official source checkout at `work:///cards/card-q-b-a/ghidra-source` freshly reports the same source HEAD. This intake did not rebuild Ghidra itself; manifests identify actual inherited distribution bytes, not a signature or independent upstream reproducibility claim.
* JDK `/work/dosbox-y/.saivage/work/cards/card-p-e-b/deps/jdk-25.0.5+8`: freshly executed Temurin25.0.5+8-LTS. Wrapper Gradle9.8.2 downloaded to owned GRADLE_USER_HOME. `jdk-inputs-manifest.json`, `gradle-inputs-manifest.json`, `build-inputs-manifest.json` identify resolved inputs; runtime Python wheel dependencies/hashes in `python-resolved.txt`, `artifacts-manifest.json`. Build backend isolation succeeded but pip did not expose its resolved hatchling dependency versions; no complete offline build-backend lock is claimed.

Actual build commands (proc-6a94227f7f99 and proc-062817862172):

```
export JAVA_HOME=/work/dosbox-y/.saivage/work/cards/card-p-e-b/deps/jdk-25.0.5+8
export PATH="$JAVA_HOME/bin:$PATH" GRADLE_USER_HOME="$S/gradle-home"
cd "$S/upstream"
./gradlew --no-daemon buildExtension -PGHIDRA_INSTALL_DIR="$S/consumer"
python3 -m venv "$S/build-venv"
"$S/build-venv/bin/pip" wheel --wheel-dir "$S/wheels" "$S/upstream"
```

Only buildExtension, no deploy/setup/stopGhidra task. Python zipfile extracted ZIP manually to consumer/Ghidra/Extensions. Separate E/installed venv installed with `pip install --no-index --find-links "$S/wheels" ghidra-mcp-bridge`. Wheel includes bridge package rather than checkout shim. Absolute installed entrypoint is `/tmp/card-t-a-stock-ms2ci3/installed/bin/bridge-mcp-ghidra`; probe's cwd is E, outside checkout. Actual ZIP SHA256 `06613ca30247ffd8ce73514b4d0a98918989e7fd6181988abad44abde820d2f8`; JAR `79fd26562cc56b751b058df41660c4462877f2b53296df9d8735eb4161a3e008`; wheel `439ec96aca69344dc32cc89bf56f9a872bb37d4189a0cf794b1add88ccabf1db`.

## Actual installed proof

Tiny native fixture source: `int main(void) { return 42; }`, compiled `cc -g -O0`. Import command with JAVA_HOME/PATH as above and `_JAVA_OPTIONS=-Duser.home=$E/home`:

```
"$E/consumer/support/analyzeHeadless" "$E/files" intake -import "$E/files/tiny" -noanalysis
```

proc-0d37ac49cfa4 explicitly reports import/save success. Launch reproduction is `INTAKE=$S JDK=$JAVA_HOME bash tests/ghidra/stock-intake/launch.sh`; then `INTAKE=$S "$S/installed/bin/python" tests/ghidra/stock-intake/probe.py`. Probe launches the absolute external installed entrypoint, default normal lazy stdio mode, project intake, explicit URL127.0.0.1:18979, strict selectors1, scripts0, external debugger proxies0, owned file root. Java uses loopback TCP and owned UDS/runtime/home. Live ss showed PID156015 bound only127.0.0.1:18979. Bridge chooses matching UDS before explicit URL; URL is configured, not proof of TCP MCP transport. HTTP live schema/health/instance probes used explicit loopback TCP.

proc-3c4d02ace17a passed count/refusal assertions, repeated successful metadata and captured tools/list_changed. `initialize.json`: protocol2025-11-25, tools.listChanged true, server ghidra-mcp (SDK version1.30.0, not plugin version). `catalog-lazy.json`:77=8 static+69 default group tools. `load_tool_group.json` adds130; `catalog-full.json`:207 tools, complete live MCP schemas. `notifications.json`:two tools/list_changed. `live-schema.json`:200 descriptors; health reports201 registered endpoints. These counts describe different surfaces, not missing test cases. `live-routing-inventory.json` records actual categories, verbs, read_only/destructive and parameter selectors; schema has no separate scope field. Server/project/program routing is established from parameters and owning service source, not invented metadata. Live instance_info identifies headless7.0.0, intake and /tiny; health records Ghidra12.2/JDK25.0.5.

Five actual MCP witnesses, raw `0-` through `4-refusal-*.json`: project listing contains /tiny; missing get_metadata selector explicitly refused; explicit /tiny metadata succeeds (x86:LE:64:default); script inline explicitly disabled; outside-root owned tiny file import explicitly denied. Earlier refusal trial used /etc/hosts path, rejected before access/import; no contents collected. Final trial uses owned `E/outside-root-tiny.c`. The disabled-script probe is a comment only, and no script executed. No GUI execution endpoint invoked.

## Scope and limitations

This is the complete **headless server's** stock catalog, not a restricted overlay and not all-tool functional coverage. GhidraMCPPlugin.buildScanner additionally includes DebuggerService, PromptPolicyService and GuiToolService; headless server uses HeadlessManagementService. GUI-specific tools are neither silently counted as headless successes nor live-qualified. Full GUI, broader workflows, server repositories/authentication, debugger/emulation, mutation semantics, same-instance DOSBox and independent fresh reproduction remain parent obligations. No DOSBox/DuneII inspection, launch, helper resurrection or product execution changes.

Upstream LICENSE is Apache2.0, NOTICE credits Ben Ethington/contributors and LaurieWired derivation. Wheel carries LICENSE/NOTICE; Java ZIP contains neither. `S/licenses` preserves upstream and Ghidra license text; original Ghidra distribution also retains its licenses/bom. Packaging legal/distribution adequacy is not accepted or repaired here; do not publish bare ZIP as a legally qualified release. Compiling emitted deprecation/removal and future Gradle10 warnings; no Java test suite run. Discovery inventories are not semantic test passes.

## Failures and resources

All process logs retained under `work:///cards/card-t-a/processes/<id>/{stdout,stderr}.log` where present. Initial PATH lacked Java. Initial import used invalid --import (proc-744c2f7f88f1), read default /home/salva Ghidra preferences/log path. Next shell ended0 due later sed, not successful import: Ghidra rejects hidden `.saivage` project-path element. First server proc-d56c7e7e88c9 still listened despite failed project open; killed via tool. Second server proc-bf5cfcb1c005 similarly listened with missing project marker; killed. `first-no-project-proof` preserves earlier advertised catalog but it is not functional acceptance. Correct external import avoided dot path without source patch. Final server proc-5b115feb137e opened intake and /tiny; killed after final probe. These are distinct inputs/effects, not retroactive success. No uncertain GUI replay occurred. Final port/process/socket inspection and installed snapshot are retained with completion output; stale runtime files may remain. No inherited resource cleanup claimed.

Prior package-f1-composed remains unchanged: production48ba7df01b5f65212fce627646abf5b5e7790a93/tree3df6aad112a0e2ec62a89aab1b803f2edab39ba3. Its three identity file hashes freshly match project v39. All inherited restricted packages/adapters/receipts and outer aggregate index preserved. Cumulative root unknown native/GUI/Pause/GDB/Xvfb/socket effects remain governed by project status v39, not settled by this owned listener check.
