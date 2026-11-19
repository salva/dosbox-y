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
/** Owned installed runtime harness. File gates do not replay effects. */
public class CombinedInstalledWitness {
 static Path gates; static PluginTool debugger;
 static ghidra.program.model.listing.Program fixture;
 static String nonce;
 static Object provider, tcp, scanner, traceManager;
 static void routeAnchor(String phase,FrontEndTool front,ghidra.framework.model.Project project,OwnedClosure.McpOwner owner)throws Exception {
  routeAnchor(phase,front,project,owner,0,false);
 }
 static void routeAnchor(String phase,FrontEndTool front,ghidra.framework.model.Project project,OwnedClosure.McpOwner owner,int count,boolean active)throws Exception {
  edt(()->{
   Object s=OwnedClosure.McpOwner.field(owner.server,"scanner"), p=OwnedClosure.McpOwner.field(s,"programProvider"), t=OwnedClosure.McpOwner.field(owner.server,"tcp");
   var m=debugger.getService(DebuggerTraceManagerService.class);
   if(traceManager==null){scanner=s;provider=p;tcp=t;traceManager=m;}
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
   if((c.getTrace()!=null)!=active||m.getOpenTraces().size()!=count)throw new IllegalStateException("unexpected open or active trace at "+phase);
   j.addProperty("frontendRegistrations",registrations.size());
   var roster=new JsonArray();roster.add(tools[0].getName());j.add("runningTools",roster);
   j.addProperty("openTraces",m.getOpenTraces().size());j.addProperty("traceActive",active);
   receipt("ROUTE_"+phase,j.toString());return null;
  });
 }
 static void fixtureWriteReadback(String milestone, boolean dirty)throws Exception {
  edt(()->{
   String actual=fixture.getListing().getComment(ghidra.program.model.listing.CommentType.PLATE,fixture.getMinAddress());
   if(!("Owned write "+nonce).equals(actual))
    throw new IllegalStateException("wrong retained marker at "+milestone);
   if(fixture.getCurrentTransactionInfo()!=null)
    throw new IllegalStateException("active fixture transaction at "+milestone);
   if(fixture.isChanged()!=dirty)
    throw new IllegalStateException("wrong retained dirty state at "+milestone);
   receipt(milestone,actual);return null;
  });
 }
 static long clientPid;
 static String clientStart;
 static String startTicks(long pid)throws IOException {
  var stat=Files.readString(Path.of("/proc",Long.toString(pid),"stat"));
  return stat.substring(stat.lastIndexOf(')')+1).trim().split("\\s+")[19];
 }
 static void bindClient()throws Exception {
  var active=JsonParser.parseString(Files.readString(gates.resolve("ACTIVE_CLIENT.json"))).getAsJsonObject().getAsJsonObject("value");
  if(!nonce.equals(active.get("nonce").getAsString()))throw new IllegalStateException("active client nonce mismatch");
  clientPid=active.get("pid").getAsLong();
  clientStart=active.get("start_ticks").getAsString();
  if(clientPid<=0||!clientStart.equals(startTicks(clientPid)))throw new IllegalStateException("active client PID/start mismatch");
  receipt("ACTIVE_CLIENT_BOUND",clientPid+":"+clientStart);
 }
 static void consumeClient(Path gates,String nonce,long expectedPid,String expectedStart)throws Exception {
  var permitPath=gates.resolve("ACTIVE_CLIENT_REAP.json");
  var permit=JsonParser.parseString(Files.readString(permitPath)).getAsJsonObject().getAsJsonObject("value");
  long pid=permit.get("pid").getAsLong();
  if(expectedPid<=0||pid!=expectedPid||!expectedStart.equals(permit.get("start_ticks").getAsString())||
     !nonce.equals(permit.get("nonce").getAsString())||permit.get("wait").getAsInt()!=0||
     !permit.get("stdin_eof").getAsBoolean()||!permit.get("stdout_eof").getAsBoolean()||ProcessHandle.of(pid).isPresent())
   throw new IllegalStateException("invalid active client close permit");
  var consumed=gates.resolve("ACTIVE_CLIENT_REAP_CONSUMED.json");
  Files.createFile(consumed);
  Files.move(permitPath,consumed,StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
 }
 static <T>T edt(Callable<T> c)throws Exception {var f=new CompletableFuture<T>(); SwingUtilities.invokeAndWait(()->{try{f.complete(c.call());}catch(Throwable t){f.completeExceptionally(t);}});return f.get();}
 static void receipt(String n,String value)throws Exception {Files.writeString(gates.resolve(n+".receipt"),value,StandardOpenOption.CREATE_NEW);System.out.println(n+" "+value);}
 // Last-resort JVM boundary, not evidence of native cleanup. Covers modal/EDT
 // stalls even before BEFORE. No retry.
 static void watchdog() {Thread.ofPlatform().daemon().start(()->{try{Thread.sleep(900_000);receipt("WATCHDOG_UNKNOWN","900s process ceiling; cleanup UNKNOWN; no replay");}catch(Exception e){e.printStackTrace();}System.exit(3);});}
 static void gate(String n)throws Exception {Files.writeString(gates.resolve(n+".ready"),"ready");long end=System.nanoTime()+TimeUnit.SECONDS.toNanos(120);while(!Files.exists(gates.resolve(n+".go"))){if(Files.exists(gates.resolve("scenario.abort")))throw new TimeoutException("supervisor scenario aborted: "+n);if(System.nanoTime()>end)throw new TimeoutException(n);Thread.sleep(100);}}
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
 static void staticFixture(GhidraProject project,JsonObject paths)throws Exception {
  var language=ghidra.program.util.DefaultLanguageService.getLanguageService().getLanguage(new ghidra.program.model.lang.LanguageID("x86:LE:16:Real Mode"));
  var program=project.importProgram(new File(paths.get("fixture").getAsString()),ghidra.app.util.opinion.BinaryLoader.class,language,language.getDefaultCompilerSpec());
  // The seed is saved before MCP publication; suppress only first-open analysis.
  // This witness does not analyze or claim analysis coverage.
  int tx=program.startTransaction("owned explicit analysis policy");
  fixture=program;nonce=UUID.randomUUID().toString().replace("-", "");
  try{program.setName("routing.com");program.getListing().setComment(program.getMinAddress(),ghidra.program.model.listing.CommentType.PLATE,"Owned seed "+nonce);ghidra.program.util.GhidraProgramUtilities.markProgramNotToAskToAnalyze(program);}finally{program.endTransaction(tx,true);}
  project.saveAs(program,"/","routing.com",false);
  edt(()->{
   var manager=debugger.getService(ProgramManager.class);
   manager.openProgram(program);
   if(Arrays.stream(manager.getAllOpenPrograms()).noneMatch(p->p==program))
    throw new IllegalStateException("tool did not retain the exact fixture");
   // GhidraProject.saveAs opens a wrapper-owned editing transaction. Release
   // that consumer before publication; ProgramManager retains the same object.
   project.close(program);
   if(program.isClosed()||program.isChanged()||program.getCurrentTransactionInfo()!=null||
      !program.getDomainFile().getPathname().equals("/routing.com")||
      !("Owned seed "+nonce).equals(program.getListing().getComment(ghidra.program.model.listing.CommentType.PLATE,program.getMinAddress())))
    throw new IllegalStateException("fixture not clean and retained after wrapper release");
   return null;
  });
  receipt("STATIC_FIXTURE","/routing.com bytes="+sha(Path.of(paths.get("fixture").getAsString()))+" language="+program.getLanguageID());
 }
 record Owners(GhidraProject project,FrontEndTool front,OwnedClosure.McpOwner mcp) {}
 static Owners boot(String[] a)throws Exception {
 return boot(a, CombinedInstalledWitness::descriptor);
 }
 @FunctionalInterface interface DescriptorReader { JsonObject read(String[] args) throws Exception; }
 static Owners boot(String[] a,DescriptorReader reader)throws Exception {
 var d=reader.read(a);var paths=d.getAsJsonObject("paths");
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
 reader.read(a);
 edt(()->{front.addPlugin("com.xebyte.GhidraMCPPlugin");return null;});
 return new Owners(project,front,new OwnedClosure.McpOwner());
 }
 static void run(String[] a)throws Exception {
 var owners=boot(a);var project=owners.project();var front=owners.front();var mcpOwner=owners.mcp();
 routeAnchor("BEFORE",front,project.getProject(),mcpOwner);
 gate("before");bindClient();gate("write");
 fixtureWriteReadback("FIXTURE_DIRTY",true);gate("save");
 fixtureWriteReadback("FIXTURE_CLEAN",false);
 routeAnchor("AFTER",front,project.getProject(),mcpOwner);gate("after");
 fixtureWriteReadback("FIXTURE_CLOSE_CLEAN",false);
 consumeClient(gates,nonce,clientPid,clientStart);
 closeOwned(project,front,mcpOwner);
 }
 static void closeOwned(GhidraProject project,FrontEndTool front,OwnedClosure.McpOwner mcpOwner)throws Exception {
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
