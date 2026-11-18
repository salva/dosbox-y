/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.*;
import com.google.gson.*;
import java.security.MessageDigest;
import javax.swing.*;
import ghidra.*;
import ghidra.framework.*;
import ghidra.framework.main.FrontEndTool;
import ghidra.base.project.GhidraProject;
import ghidra.framework.plugintool.PluginTool;
import ghidra.app.services.*;
import ghidra.debug.api.tracermi.TraceRmiLaunchOffer;
import ghidra.util.task.*;
/** Owned installed runtime harness. File gates do not replay effects. */
public class CombinedInstalledWitness {
 static Path gates; static PluginTool debugger; static TraceRmiLaunchOffer.LaunchResult result;
 static ghidra.program.model.listing.Program fixture;
 static String nonce;
 static Object provider, tcp, scanner, traceManager;
 static void routeAnchor(String phase,FrontEndTool front,ghidra.framework.model.Project project,OwnedClosure.McpOwner owner)throws Exception {
  edt(()->{
   Object s=OwnedClosure.McpOwner.field(owner.server,"scanner"), p=OwnedClosure.McpOwner.field(s,"programProvider"), t=OwnedClosure.McpOwner.field(owner.server,"tcp");
   var m=debugger.getService(DebuggerTraceManagerService.class);
   if(phase.equals("BEFORE")){scanner=s;provider=p;tcp=t;traceManager=m;}
   var registrations=(Map<?,?>)OwnedClosure.McpOwner.field(owner.manager,"tools");
   var tools=project.getToolManager().getRunningTools();
   if(OwnedClosure.McpOwner.field(owner.manager,"server")!=owner.server||s!=scanner||p!=provider||t!=tcp||m==null||m!=traceManager||
      OwnedClosure.McpOwner.field(owner.manager,"lastScanner")!=s||OwnedClosure.McpOwner.field(p,"tool")!=front||front.getProject()!=project||project.isClosed()||
      registrations.size()!=1||registrations.values().iterator().next()!=front||tools.length!=1||tools[0]!=debugger||debugger.getProject()!=project)
    throw new IllegalStateException("retained routing owner mismatch");
   var endpoint=((com.sun.net.httpserver.HttpServer)t).getAddress();
   if(!"127.0.0.1".equals(endpoint.getAddress().getHostAddress())||endpoint.getPort()!=8089)throw new IllegalStateException("unexpected actual endpoint");
   var proc=ProcessHandle.current();var c=m.getCurrent();var j=new JsonObject();
   j.addProperty("pid",proc.pid());j.addProperty("start",proc.info().startInstant().orElseThrow().toString());
   j.addProperty("locator",Path.of(project.getProjectLocator().getLocation(),project.getProjectLocator().getName()).toString());
   j.addProperty("url","http://"+endpoint.getAddress().getHostAddress()+":"+endpoint.getPort());j.addProperty("nonce",nonce);
   j.addProperty("address",fixture.getMinAddress().toString());
   if(c.getTrace()!=null||!m.getOpenTraces().isEmpty())throw new IllegalStateException("unexpected open or active trace");
   receipt("ROUTE_"+phase,j.toString());return null;
  });
 }
 static void fixtureWriteReadback()throws Exception {
  edt(()->{
   String actual=fixture.getListing().getComment(ghidra.program.model.listing.CommentType.PLATE,fixture.getMinAddress());
   if(!("Owned write "+nonce).equals(actual))throw new IllegalStateException("bridge write did not reach retained program");
   receipt("FIXTURE_WRITE_CONFIRMED",actual);return null;
  });
 }
 static <T>T edt(Callable<T> c)throws Exception {var f=new CompletableFuture<T>(); SwingUtilities.invokeAndWait(()->{try{f.complete(c.call());}catch(Throwable t){f.completeExceptionally(t);}});return f.get();}
 static void receipt(String n,String value)throws Exception {Files.writeString(gates.resolve(n+".receipt"),value,StandardOpenOption.CREATE_NEW);System.out.println(n+" "+value);}
 // Last-resort JVM boundary, not evidence of native cleanup. Covers modal/EDT
 // stalls even before BEFORE. Never attempts a second launch or FD3 request.
 static void watchdog() {Thread.ofPlatform().daemon().start(()->{try{Thread.sleep(900_000);receipt("WATCHDOG_UNKNOWN","900s process ceiling; native effects/cleanup UNKNOWN; no replay");}catch(Exception e){e.printStackTrace();}System.exit(3);});}
 static void gate(String n)throws Exception {Files.writeString(gates.resolve(n+".ready"),"ready");long end=System.nanoTime()+TimeUnit.SECONDS.toNanos(120);while(!Files.exists(gates.resolve(n+".go"))){if(Files.exists(gates.resolve("scenario.abort")))throw new TimeoutException("supervisor scenario aborted: "+n);if(System.nanoTime()>end)throw new TimeoutException(n);Thread.sleep(100);}}
 static void identity(String phase)throws Exception {edt(()->{var m=debugger.getService(DebuggerTraceManagerService.class);var c=m.getCurrent();System.out.println("IDENTITY "+phase+" pid="+ProcessHandle.current().pid()+" start="+ProcessHandle.current().info().startInstant()+" project="+debugger.getProject().getProjectLocator()+" tool="+System.identityHashCode(debugger)+" coordinates="+c+" traceIdentity="+System.identityHashCode(c.getTrace())+" target="+c.getTarget());return null;});}
 public static void main(String[] a){try{run(a);}catch(Throwable t){t.printStackTrace();try{Thread.sleep(30_000);}catch(InterruptedException e){Thread.currentThread().interrupt();}System.exit(1);}}
 static String sha(Path p)throws Exception{return HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256").digest(Files.readAllBytes(p)));}
 static JsonObject descriptor(String[] a)throws Exception {
  if(a.length!=2||!a[0].equals("--descriptor")||!Path.of(a[1]).isAbsolute())throw new IllegalArgumentException("--descriptor ABS path only");
  Path classes=Path.of(CombinedInstalledWitness.class.getProtectionDomain().getCodeSource().getLocation().toURI()).toRealPath();
  // This is an executable dependency beside this class, never descriptor discovery.
  Path parser=classes.getParent().resolve("admission.py").toRealPath();
  var supplied=JsonParser.parseString(Files.readString(Path.of(a[1]))).getAsJsonObject();
  Process verifier=new ProcessBuilder(supplied.getAsJsonObject("paths").get("supervisor_python").getAsString(),"-B",parser.toString(),"--descriptor",a[1]).redirectError(ProcessBuilder.Redirect.INHERIT).start();
  String output=new String(verifier.getInputStream().readAllBytes(),java.nio.charset.StandardCharsets.UTF_8);
  if(verifier.waitFor()!=0)throw new IllegalArgumentException("descriptor verification refused");
  return JsonParser.parseString(output).getAsJsonObject();
 }
 static void loaded(JsonObject d,String cls,String key)throws Exception {
  Path actual=Path.of(Class.forName(cls).getProtectionDomain().getCodeSource().getLocation().toURI()).toRealPath();
  Path expected=Path.of(d.getAsJsonObject("paths").get(key).getAsString());
  String hash=sha(actual);receipt("LOADED_"+key,actual+" sha256="+hash);
  if(!actual.equals(expected)||!hash.equals(d.getAsJsonObject("manifest").getAsJsonObject(expected.toString()).get("sha256").getAsString()))throw new IllegalStateException("loaded identity mismatch: "+key);
 }
 static Object attribute(ghidra.trace.model.target.TraceObject o,long snap,String key){var v=o.getAttribute(snap,key);return v==null?null:v.getValue();}
 static CompletableFuture<?> remote(String method,Map<String,Object> arguments)throws Exception {
  return edt(()->{
   var stamp=ghidra.app.plugin.core.debug.service.tracermi.DosboxSelectionGuard.selection(debugger);
   if(stamp==null||stamp.connection()!=result.connection()||stamp.trace()!=result.trace())throw new IllegalStateException("not owned live selection");
   var entry=result.connection().getMethods().get(method);
   if(entry==null)throw new IllegalStateException("missing fixed method "+method);
   receipt("SEND_"+method,"stamp="+stamp+" arguments="+arguments);
   return ghidra.app.plugin.core.debug.service.tracermi.DosboxSelectionGuard.carrying(stamp,()->entry.invokeAsync(arguments).toCompletableFuture());
  });
 }
 static ghidra.trace.model.target.TraceObject process(){return result.trace().getObjectManager().getObjectByCanonicalPath(ghidra.trace.model.target.path.KeyPath.parse("Processes[guest]"));}
 static void staticFixture(GhidraProject project,JsonObject paths)throws Exception {
  var language=ghidra.program.util.DefaultLanguageService.getLanguageService().getLanguage(new ghidra.program.model.lang.LanguageID("x86:LE:16:Real Mode"));
  var program=project.importProgram(new File(paths.get("fixture").getAsString()),ghidra.app.util.opinion.BinaryLoader.class,language,language.getDefaultCompilerSpec());
  // Raw tiny fixture is explicitly disassembled through the installed bridge;
  // suppress only stock first-open Analyze? modal, not an analysis-success flag.
  int tx=program.startTransaction("owned explicit analysis policy");
  if(Boolean.getBoolean("owned.zero.native")){fixture=program;nonce=UUID.randomUUID().toString();}
  try{program.setName("routing.com");if(nonce!=null)program.getListing().setComment(program.getMinAddress(),ghidra.program.model.listing.CommentType.PLATE,"Owned seed "+nonce);ghidra.program.util.GhidraProgramUtilities.markProgramNotToAskToAnalyze(program);}finally{program.endTransaction(tx,true);}
  project.saveAs(program,"/","routing.com",false);
  edt(()->{debugger.getService(ProgramManager.class).openProgram(program);return null;});
  receipt("STATIC_FIXTURE","/routing.com bytes="+sha(Path.of(paths.get("fixture").getAsString()))+" language="+program.getLanguageID());
 }
 static void mapping()throws Exception {
  edt(()->{
   // Explicit live focus after initial activation, never an effect retry.
   var manager=debugger.getService(DebuggerTraceManagerService.class);
   var current=manager.getCurrent();
   if(current.getTrace()!=result.trace()||current.getTarget()==null||!result.connection().getTargets().contains(current.getTarget()))throw new IllegalStateException("live focus not owned");
   manager.activateSnap(current.getTarget().getSnap());
   var s=ghidra.app.plugin.core.debug.service.tracermi.DosboxSelectionGuard.selection(debugger);
   if(s==null||s.connection()!=result.connection()||s.trace()!=result.trace()||!Boolean.TRUE.equals(s.loadValid()))throw new IllegalStateException("mapping requires owned valid load");
   var module=result.trace().getObjectManager().getObjectByCanonicalPath(ghidra.trace.model.target.path.KeyPath.parse("Processes[guest].Modules[COM]"));
   var range=(ghidra.program.model.address.AddressRange)attribute(module,s.liveSnap(),"_range");
   var program=debugger.getService(ProgramManager.class).getCurrentProgram();
   if(program==null||!program.getDomainFile().getPathname().equals("/routing.com")||range.getLength()!=5)throw new IllegalStateException("wrong mapping fixture");
   var lifespan=ghidra.trace.model.Lifespan.at(s.liveSnap());
   debugger.getService(DebuggerStaticMappingService.class).addMapping(new ghidra.trace.model.DefaultTraceLocation(result.trace(),null,lifespan,range.getMinAddress()),new ghidra.program.util.ProgramLocation(program,program.getMinAddress()),5,false);
   receipt("LOAD_MAP","load="+s.identity()+" snap="+s.liveSnap()+" dynamic="+range+" static="+program.getMinAddress()+" lifespan="+lifespan);
   return null;
  });
 }
 static void finalWait(String expected)throws Exception {
  long end=System.nanoTime()+TimeUnit.SECONDS.toNanos(35);
  while(System.nanoTime()<end){
   boolean complete=edt(()->{
    var stamp=ghidra.app.plugin.core.debug.service.tracermi.DosboxSelectionGuard.selection(debugger);
    if(stamp==null||stamp.connection()!=result.connection()||stamp.trace()!=result.trace()||stamp.process()==null||!Boolean.TRUE.equals(stamp.loadValid()))throw new IllegalStateException("wait evidence not current connected owned load");
    long snap=stamp.liveSnap();var p=stamp.process();Object knowledge=attribute(p,snap,"WaitKnowledge");
    if(!"KNOWN".equals(knowledge)&&!"ERROR".equals(knowledge))return false;
    Object op=attribute(p,snap,"WaitOperation"),raw=attribute(p,snap,"WaitResult");
    if(!expected.equals(op))return false; // prior operation's retained receipt is not this completion
    if(!(raw instanceof String))throw new IllegalStateException("wrong final wait result");
    var nativeResult=JsonParser.parseString((String)raw).getAsJsonObject();
    var record=new JsonObject();record.addProperty("knowledge",knowledge.toString());record.addProperty("operation",op.toString());record.add("native",nativeResult);record.addProperty("snap",snap);record.addProperty("load",stamp.identity());record.addProperty("connection",System.identityHashCode(stamp.connection()));record.addProperty("trace",System.identityHashCode(stamp.trace()));record.addProperty("coordinates",stamp.coordinates().toString());
    receipt("FINAL_SOLE_WAIT_"+expected,record.toString());
    if(!"KNOWN".equals(knowledge)||!"stopped".equals(nativeResult.get("state").getAsString()))throw new IllegalStateException("native final failure, no replay");
    return true;
   });
   if(complete)return;Thread.sleep(100);
  }
  receipt("NATIVE_UNKNOWN","no current final sole-owner projection before deadline; never retry");throw new TimeoutException("native final evidence");
 }
 static void run(String[] a)throws Exception {
 var d=descriptor(a);var paths=d.getAsJsonObject("paths");
 gates=Path.of(paths.get("gates").getAsString());
 if(!Path.of(System.getProperty("java.home")).toRealPath().equals(Path.of(paths.get("java").getAsString()).getParent().getParent().toRealPath()))throw new IllegalStateException("actual Java home mismatch");
 if(!Path.of(System.getProperty("user.home")).toRealPath().equals(Path.of(paths.get("java_home").getAsString())))throw new IllegalStateException("actual Java user.home mismatch");
 watchdog();var cfg=new GhidraApplicationConfiguration();cfg.setShowSplashScreen(false);
 var privateRoot=gates.getParent().toRealPath();
 cfg.setApplicationLogFile(gates.resolve("application.log").toFile());
 cfg.setScriptLogFile(gates.resolve("script.log").toFile());
 var layout=new GhidraApplicationLayout(new File(paths.get("consumer").getAsString()));
 for(var dir:java.util.List.of(layout.getUserSettingsDir(),layout.getUserCacheDir(),layout.getUserTempDir()))
  if(!dir.toPath().toRealPath().startsWith(privateRoot))throw new IllegalStateException("shared application directory: "+dir);
 Files.writeString(layout.getUserSettingsDir().toPath().resolve("FrontEndTool.xml"),
  "<FRONTEND VERSION=\"12.2\"><TOOL_CONFIG><ICON LOCATION=\"icon.gif\"/><TOOL TOOL_NAME=\"Project Window\" INSTANCE_NAME=\"\"><OPTIONS/></TOOL></TOOL_CONFIG></FRONTEND>",StandardOpenOption.CREATE_NEW);
 Application.initializeApplication(layout,cfg);
 loaded(d,"com.xebyte.GhidraMCPPlugin","extension");
 loaded(d,"dosbox.ghidra.DosboxTraceRmiLaunchOpinion","launcher");
 var project=GhidraProject.createProject(paths.get("project").getAsString(),"combined",false);project.setDeleteOnClose(false);
 var front=edt(()->{var f=new FrontEndTool(project.getProjectManager());f.setActiveProject(project.getProject());return f;});
 var chest=project.getProject().getToolServices().getToolChest();
 var xml=chest.getToolTemplate("Debugger").saveToXml();var toolXml=xml.getChild("TOOL");
 toolXml.removeChildren("EXTENSIONS");var extensions=new org.jdom2.Element("EXTENSIONS");
 for(var info:ghidra.framework.project.extensions.ExtensionInstallationInfo.get()){
  var extension=new org.jdom2.Element("EXTENSION").setAttribute("NAME",info.getExtension().getName());
  for(var c:info.getClassInfos())if(c.suffix().equals("Plugin"))extension.addContent(new org.jdom2.Element("PLUGIN").setAttribute("CLASS",c.name()));
  extensions.addContent(extension);
 }
 toolXml.addContent(extensions);
 for(var pkg:toolXml.getChildren("PACKAGE")){
  pkg.addContent(new org.jdom2.Element("EXCLUDE").setAttribute("CLASS","com.xebyte.GhidraMCPPlugin"));
  for(var inc:new ArrayList<>(pkg.getChildren("INCLUDE")))if("com.xebyte.GhidraMCPPlugin".equals(inc.getAttributeValue("CLASS")))pkg.removeContent(inc);
 }
 chest.replaceToolTemplate(new ghidra.framework.project.tool.GhidraToolTemplate(xml,"owned-combined-debugger-config"));
 Files.writeString(gates.resolve("Debugger-config.xml"),new org.jdom2.output.XMLOutputter().outputString(xml),StandardOpenOption.CREATE_NEW);
 debugger=project.getProject().getToolServices().launchTool("Debugger", java.util.List.of());
 if(debugger==null)throw new AssertionError("no Debugger template");
 staticFixture(project,paths);
 // Match the qualified startup route: no partial-tool publication.
 descriptor(a);
 edt(()->{front.addPlugin("com.xebyte.GhidraMCPPlugin");return null;});
 var mcpOwner=new OwnedClosure.McpOwner();
 if(Boolean.getBoolean("owned.zero.native"))routeAnchor("BEFORE",front,project.getProject(),mcpOwner);
 identity("BEFORE");gate("before");
 if(Boolean.getBoolean("owned.zero.native")){fixtureWriteReadback();
  routeAnchor("AFTER",front,project.getProject(),mcpOwner);gate("after");
  closeOwned(project,front,mcpOwner);return;
 }
 System.setProperty("dosbox.lua",paths.get("lua").getAsString());System.setProperty("dosbox.launch.entry",paths.get("host").getAsString());System.setProperty("dosbox.launch.config",paths.get("config").getAsString());
 var launcher=debugger.getService(TraceRmiLauncherService.class);
 var offers=launcher.getOffers(null).stream().filter(x->x.getConfigName().equals("DOSBoxManagedLua12_2")).toList();if(offers.size()!=1)throw new AssertionError("offers="+offers);
 var f=new CompletableFuture<TraceRmiLaunchOffer.LaunchResult>();
 edt(()->{new TaskLauncher(new Task("Owned registered launch",true,false,false){public void run(TaskMonitor m){try{f.complete(offers.getFirst().launchProgram(m,null));}catch(Throwable t){f.completeExceptionally(t);}}},debugger.getToolFrame(),0);return null;});
 try {result=f.get(140,TimeUnit.SECONDS);} catch(Throwable startup){receipt("STARTUP_UNKNOWN",startup+"; terminal no replay/cleanup/probes");System.exit(3);throw startup;}if(result.exception()!=null){receipt("STARTUP_UNKNOWN",result.exception()+"; launcher effects unqualified; terminal no replay/cleanup/probes");System.exit(3);throw new AssertionError(result.exception());}
 System.out.println("CONNECTION "+result.connection()+" identity="+System.identityHashCode(result.connection())+" trace="+result.trace());
 Throwable failure=null;
 try {
 identity("DURING");mapping();gate("during");
 var placement=edt(()->{
  var s=ghidra.app.plugin.core.debug.service.tracermi.DosboxSelectionGuard.selection(debugger);
  var module=result.trace().getObjectManager().getObjectByCanonicalPath(ghidra.trace.model.target.path.KeyPath.parse("Processes[guest].Modules[COM]"));
  var range=(ghidra.program.model.address.AddressRange)attribute(module,s.liveSnap(),"_range");
  return ghidra.app.plugin.core.debug.service.tracermi.DosboxSelectionGuard.placement(s,range.getMinAddress().add(3));
 });
 remote("break_execute",placement).get(10,TimeUnit.SECONDS);
 var owned=edt(()->result.trace().getObjectManager().getAllObjects().filter(o->o.getCanonicalPath().toString().matches("Processes\\[guest\\]\\.Breakpoints\\[\\d+\\]")).toList());
 if(owned.size()!=1)throw new IllegalStateException("exact owned registration missing/ambiguous");
 receipt("OWNED_BREAKPOINT",owned.getFirst().getCanonicalPath().toString());
 remote("delete_breakpoint",Map.of("breakpoint",owned.getFirst())).get(10,TimeUnit.SECONDS);
 receipt("OWNED_BREAKPOINT_REMOVED","exact object="+owned.getFirst().getCanonicalPath());
 edt(()->{var steps=debugger.getAllActions().stream().filter(x->x.getOwner().equals("DebuggerControlPlugin")&&x.getName().equals("Step Into")).toList();if(steps.size()!=1)throw new AssertionError("Step count="+steps.size());var step=steps.getFirst();var ctx=new docking.DefaultActionContext();if(!step.isEnabledForContext(ctx))throw new IllegalStateException("Step not enabled");receipt("ACTION_DISPATCHED","pid="+ProcessHandle.current().pid()+" connection="+System.identityHashCode(result.connection())+" trace="+System.identityHashCode(result.trace())+" coordinates="+debugger.getService(DebuggerTraceManagerService.class).getCurrent());step.actionPerformed(ctx);receipt("ACTION_RETURNED","EDT actionPerformed returned; native admission/completion UNKNOWN without direct evidence");return null;});
 finalWait("step");gate("observed");
 // One continue and one Break request, never a retry. Acknowledgement is not
 // completion: only the sole Lua owner's projected consuming Wait qualifies.
 remote("resume",Map.of("process",process())).get(10,TimeUnit.SECONDS);
 receipt("CONTINUE_ACK","reverse method returned; native stop UNKNOWN");
 remote("interrupt",Map.of("process",process())).get(10,TimeUnit.SECONDS);
 receipt("BREAK_ACK","request acknowledged; not stop evidence");
 finalWait("continue");
 }catch(Throwable t){failure=t;receipt("NATIVE_UNKNOWN",t+"; terminal no teardown/AFTER/probes");System.exit(3);throw t;}
 // Only the fully qualified successful native scenario may enter disposal.
 if(failure==null) {
 receipt("TEARDOWN_STARTED","retained owner");
 try {
 // Retained lifecycle owner only; no native process discovery or FD3 consumer.
 var session=result.sessions().values().iterator().next();Object owner=null;
 for(var field:session.getClass().getDeclaredFields())if(field.getType().getName().equals("dosbox.ghidra.ManagedLuaLaunch")){field.setAccessible(true);owner=field.get(session);}
 if(owner==null)throw new IllegalStateException("no retained lifecycle owner");
 edt(()->{debugger.getService(DebuggerTraceManagerService.class).activateTrace(null);return null;});
 receipt("DISPOSE_ACCEPTED","selection-independent retained owner, one call");
 var pending=(CompletableFuture<?>)owner.getClass().getMethod("disposeAsync").invoke(owner);
 Object disposal=pending.get(30,TimeUnit.SECONDS);receipt("DISPOSAL",disposal.toString());
 if(!(boolean)disposal.getClass().getMethod("hostExited").invoke(disposal)||!(boolean)disposal.getClass().getMethod("childExitConfirmed").invoke(disposal))throw new IllegalStateException("host exit or named child reap unconfirmed");
 CompletableFuture.runAsync(()->result.connection().waitClosed()).get(10,TimeUnit.SECONDS);receipt("CHANNEL_CLOSED","same connection="+System.identityHashCode(result.connection()));
 }catch(Throwable uncertain){
 // UNKNOWN is terminal: no identity/project probe, AFTER gate, close, or retry.
 try {receipt("TEARDOWN_UNKNOWN",uncertain.toString());}finally{System.exit(3);}
 throw new AssertionError("terminal teardown boundary returned",uncertain);
 }
 }
 // Only confirmed named disposal AND same-channel closure admit AFTER work.
 identity("AFTER");gate("after");
 closeOwned(project,front,mcpOwner);
 }
 static void closeOwned(GhidraProject project,FrontEndTool front,OwnedClosure.McpOwner mcpOwner)throws Exception {
 if(Boolean.getBoolean("owned.zero.native")){
 var token=gates.resolve("ACTIVE_CLIENT_REAP.json");
 var permit=JsonParser.parseString(Files.readString(token)).getAsJsonObject().getAsJsonObject("value");
 long pid=permit.get("pid").getAsLong();
 if(!nonce.equals(permit.get("nonce").getAsString())||permit.get("wait").getAsInt()!=0||!permit.get("stdin_eof").getAsBoolean()||!permit.get("stdout_eof").getAsBoolean()||pid<=0||ProcessHandle.of(pid).isPresent())throw new IllegalStateException("invalid active client close permit");
 var consumed=gates.resolve("ACTIVE_CLIENT_REAP_CONSUMED.json");
 Files.createFile(consumed);
 Files.move(token,consumed,StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
 }
 // Retain all identities BEFORE disposal, including frontend's frame. Stock
 // frontend disposal exits the JVM, so validate it in the shutdown hook.
 var retainedProject=project.getProject();var manager=retainedProject.getToolManager();
 var debugOwner=edt(()->new OwnedClosure(debugger,manager));
 var frontOwner=edt(()->new OwnedClosure(front,manager));
 OwnedClosure.closeTool(debugOwner);receipt("TOOL_CLOSED_NORMAL","retained debugger frame/membership/channels closed");
 edt(()->{front.setActiveProject(null);return null;});
 project.close();OwnedClosure.projectClosed(project,retainedProject,manager);
 receipt("PROJECT_CLOSED_NORMAL","retained project closed; manager/workspaces empty");
 final int exitCode=0;
 Runtime.getRuntime().addShutdownHook(new Thread(()->{try{
  frontOwner.closed();OwnedClosure.projectClosed(project,retainedProject,manager);
  mcpOwner.closed();receipt("MCP_CLOSED_NORMAL","retained worker executor terminated; retained transport threads joined; UDS channel closed/socket absent");
  receipt("FRONTEND_CLOSED_NORMAL","retained frontend frame disposed; membership/project/channels closed; scenarioCode="+exitCode);
 }catch(Exception e){e.printStackTrace();}}));
 edt(()->{front.close();return null;});
 throw new IllegalStateException("frontend close returned without exit");
 }
}
