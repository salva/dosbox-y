#!/bin/bash
# Compile the review patch against the independently reviewed, extracted v36 ingress.
set -euo pipefail
[[ $# == 2 && $1 = /* && $2 = /* && ! -e $2 ]]
export LC_ALL=C
root=$(cd "$(dirname "$0")/../../.." && pwd)
stock=$root/tests/ghidra/stock-intake
guard=$root/tests/ghidra/guarded-combined
fs=$1
a=$fs/tmp/guarded-combined
out=$2
inputs=$out/patch/tmp/guarded-combined/inputs
jdk=$fs/opt/jdk-25.0.5+8/bin/javac
mkdir -p "$inputs/classes" "$out/patch/proof/combined-effect" "$out/src"
(
  cd "$a/inputs"
  sha256sum -c <<'SHA'
f3a2f08dd5673b484ec0b008bb8329d952454c2a72f810a7375863f04c6441a2  OwnedClosure.java
af8712b0883c73d0b3528e5a4f6784c8442d92371c73dfb6d4133f866d7d9be4  qualifier_checks.py
997e1022953c562c8f67eb4845255d728045904ae98cb253274433ee272dafa2  qualifier_process.py
SHA
)
guard_java=(BeforeRelease CheckNativeLoadReceipt CombinedGates GuardedInstalledWitness GuardedNativeReceipts
            GuardedNativeSequence GuardedNativeWitness NativeLoadReceipt NativeProcessReceipt)
for name in "${guard_java[@]}"; do
  cp "$guard/$name.java" "$out/src/"
done
cp "$a/inputs/OwnedClosure.java" "$stock/CombinedInstalledWitness.java" "$out/src/"
(cd "$out/src"; sha256sum -- *.java) > "$out/java-sources.sha256"
cp "$out/src/"*.java "$guard/"effect_{contract,admission,supervisor,xprobe,bridge,channels,terminal}.py \
  "$guard/"combined_{installed_sdk,roster_gates}.py "$inputs/"
cp "$guard/seal_effect_review.sh" "$out/patch/proof/combined-effect/seal.sh"
find "$a/consumer/Ghidra" -name '*.jar' | sort > "$out/classpath-build.txt"
[[ $(wc -l < "$out/classpath-build.txt") == 203 ]]
env -i PATH=/usr/bin:/bin LANG=C.UTF-8 "$jdk" -version
env -i PATH=/usr/bin:/bin LANG=C.UTF-8 "$jdk" -cp "$(paste -sd: "$out/classpath-build.txt")" -d "$inputs/classes" "$out/src/"*.java
(cd "$out"; find patch -type f -print0 | sort -z | xargs -0 sha256sum > patch-files.sha256)
(cd "$out/patch"; { find tmp -type f; find proof/combined-effect; } | sort |
 tar --no-recursion --owner=0 --group=0 --mtime=@0 -T - -cf "$out/patch.tar")
sha256sum "$out/patch.tar"
