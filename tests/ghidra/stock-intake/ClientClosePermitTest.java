/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.nio.file.*;
import com.google.gson.*;

/** Inert control: calls exactly the JVM's permit consumer without a GUI. */
public class ClientClosePermitTest {
 static void put(Path dir,long pid,String start)throws Exception {
  var v=new JsonObject();v.addProperty("pid",pid);v.addProperty("start_ticks",start);
  v.addProperty("nonce","control");v.addProperty("wait",0);
  v.addProperty("stdin_eof",true);v.addProperty("stdout_eof",true);
  var outer=new JsonObject();outer.add("value",v);
  Files.writeString(dir.resolve("ACTIVE_CLIENT_REAP.json"),outer.toString());
 }
 static void refuse(Path dir,long pid,String start,Class<? extends Exception> expected)throws Exception {
  try {CombinedInstalledWitness.consumeClient(dir,"control",pid,start);}
  catch(Exception e){if(expected.isInstance(e))return;throw e;}
  throw new AssertionError("unexpected permit consumption");
 }
 public static void main(String[] args)throws Exception {
  Path dir=Files.createDirectory(Path.of(args[0]));
  var child=new ProcessBuilder("/bin/cat").start();
  String start;
  try {start=CombinedInstalledWitness.startTicks(child.pid());}
  finally {child.getOutputStream().close();if(child.waitFor()!=0)throw new AssertionError("child wait");}
  put(dir,child.pid()+1,start);
  refuse(dir,child.pid(),start,IllegalStateException.class);
  put(dir,child.pid(),start+"0");
  refuse(dir,child.pid(),start,IllegalStateException.class);
  if(Files.exists(dir.resolve("ACTIVE_CLIENT_REAP_CONSUMED.json")))throw new AssertionError("negative consumed");
  put(dir,child.pid(),start);
  CombinedInstalledWitness.consumeClient(dir,"control",child.pid(),start);
  put(dir,child.pid(),start);
  refuse(dir,child.pid(),start,FileAlreadyExistsException.class);
  System.out.println("PASS wrong PID, wrong start, exact wait, duplicate permit");
 }
}
