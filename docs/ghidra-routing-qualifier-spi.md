# Pinned JDK HTTP observation: public SPI does not compose with the stock provider

## Result

On Temurin **25.0.5+8**, the public `HttpServerProvider` SPI can select a harness provider but cannot give that provider the exact stock delegate through the supported public interfaces. The requested decorator is therefore unavailable under the unchanged-pins/no-module-relaxation boundary. This is a harness observation blocker, not evidence of an installed application routing bug.

`proc-f0da442048b4` tested two clean, separate JVMs. Neither opens a socket, loads an application class or changes module access:

| Path | Observed result |
| --- | --- |
| Resolve the stock provider first, then set the SPI property | Stock `sun.net.httpserver.DefaultHttpServerProvider` remains cached by reference; decorator never selected. |
| Select the SPI provider first, then clear the property | Decorator remains cached; no stock delegate is returned. |
| Instantiate the stock provider's public constructor from the harness | `IllegalAccessException`: `jdk.httpserver` does not export `sun.net.httpserver` to the harness. No access override attempted. |
| Discover another provider via `ServiceLoader` | Stock provider is not published there. |

`proc-b24d9aee4a5a` shows pinned `HttpServerProvider.provider()` uses one static cache, tries the property loader then the service loader, and directly constructs the stock provider only on fallback. `proc-6e87122afd9e` shows the two exported API packages and the non-exported implementation package; `proc-df8433df2455` shows the stock provider constructing the internal `HttpServerImpl` directly. A nested public `HttpServer.create()` call still uses the cached provider; a second class loader does not create a second platform-module cache. No module exports/opens, private JDK access, launcher patching, provider swap or replacement implementation was tried or is requested.

Reproduce, from project root using the verified card-owned qualifier plan:

```bash
q="$SAIVAGE_CARD_SHELL_ROOT/routing-new-51f2/qualifier"
j=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["paths"]["java"])' "$q/offline-plan.json")
d=$(mktemp -d "$SAIVAGE_CARD_SHELL_ROOT/http-spi-XXXXXX")
env -i PATH=/usr/bin:/bin "${j%/*}/javac" -proc:none -d "$d" tests/ghidra/routing-replacement/QualifierSpiProbe.java
env -i PATH=/usr/bin:/bin "$j" -cp "$d" QualifierSpiProbe stock
env -i PATH=/usr/bin:/bin "$j" -Dcom.sun.net.httpserver.HttpServerProvider=QualifierSpiProbe -cp "$d" QualifierSpiProbe selected
```

## Supported simpler path and narrow fallback decision

The public filter API would be simpler **if** the owning harness already held the actual `HttpContext`. At upstream `5f6c416ffe973e834644609aff1a2f7f1b93668e`, `McpHttpServer.startTcp` calls `tcp.createContext(path, sun -> guarded.handle(new SunHttpExchangeAdapter(sun)))`, discards the returned context, and starts the listener. The pinned public `HttpServer` API has no context lookup or enumeration (`proc-252382c8dc7c`); the pinned reply log captures the request line and status, not complete body bytes (`proc-a6ec80bef807`). The installed bridge sees response text but is not the required independent app-side observer. The existing retained identity/closure checkpoints cannot recover discarded contexts or prove which handler exchanged those bytes. There is no simpler supported path established under current scope. The SPI stops at the delegate gate; transparent stream forwarding and fixed-lifetime runner integration were **not** tested and must not be inferred.

Smallest fallback for the requirement owner to decide: separately scope a **supported, registration-time context handoff** precisely at the existing TCP `createContext` return, before `tcp.start()`. Keep the stock factory, listener, guarded handler and config; expose the exact context and existing handler by reference to the owning harness for the finite approved set. Prefer a public `HttpContext` filter, never route or handler replacement, and assess the actual stock `HttpExchange.setStreams`/close behavior with matched inert cases before adopting it. This requires coordination of the changed source/artifact boundary and independent affected review; it is not authorized as an edit by this card. If unchanged production and pins remain mandatory and no supported handoff is supplied, keep the combined proof blocked. Neither client-only receipts nor acceptance based on matching names or two reference snapshots is proposed.

If such a handoff is separately authorized, the next owning runner must still enforce fixed listener, handler, scanner/provider, project and sole service-bearing inner Debugger lifetime; observe the exact serial bounded exchanges without replay; account for the bridge-local discovery transform; seed/read back the owned marker; validate and consume the exact permit on the owning JVM before normal retained closure; and prove observed exact client/JVM/X reaps and post-run inventory. No candidate publication before independent affected acceptance. The v23 inert private X and transfer prerequisites retain only their original applicability; this probe adds no Ghidra, bridge, X, Lua, DOSBox or Docker effects.
