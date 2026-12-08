package com.zx81fold.emulator;
import java.util.*;
import java.io.ByteArrayOutputStream;

// W3C candidate, exclusively driven by NativeVideoWorker between normal ticks.
// No WebView exposure until this owner boundary is qualified.
final class WorkshopEntry {
 static final long SCAN=256680L, BOOT=38163414L;
 static final int MAX_KEYBOARD_LINES=200;
 static final int MAX_COMPACT_LINES=WorkshopFast.MAX_RECORD_BYTES/6;
 final long generation,request;
 private final int[] numbers;
 private final long[][] keys;
 private final byte[][] expected;
 private int line=0,key=0,phase=0; // 0 boot, 1 hold, 2 release, 3 settle
 private long left=BOOT,chord=0;
 private WorkshopFast fast;
 private int fastPhase=0;
 private long fastDeadline=0;
 private static final long[] LOAD_KEYS={1L<<33,1L|(1L<<25),1L|(1L<<25),1L<<30};
 void prepareFast(NativeMachine m){fast=WorkshopFast.build(m,numbers,expected);}
 boolean isFast(){return fast!=null;}
 byte[] exportImage(){require(fast!=null,"compiled image unavailable");return fast.image.clone();}
 static void require(boolean b,String why){if(!b)throw new IllegalStateException(why);}
 WorkshopEntry(long generation,long request,int[] n,long[][] k,byte[][] b){this(generation,request,n,k,b,false);}
 WorkshopEntry(long generation,long request,int[] n,long[][] k,byte[][] b,boolean fastPlan){
  if(generation<=0||request<=0||n==null||k==null||b==null||n.length<1||n.length>(fastPlan?MAX_COMPACT_LINES:MAX_KEYBOARD_LINES)||k.length!=n.length||b.length!=n.length)throw new IllegalArgumentException("plan shape");
  this.generation=generation;this.request=request;numbers=n.clone();keys=new long[n.length][];expected=new byte[n.length][];
  int last=-1,total=0,bytes=0;
  for(int i=0;i<n.length;i++){
   if(n[i]<1||n[i]<=last||n[i]>9999||k[i]==null||((!fastPlan||k[i].length!=0)&&k[i].length<3)||k[i].length>500||b[i]==null||b[i].length<1||b[i].length>500||(k[i].length!=0&&k[i][k[i].length-1]!=(1L<<30)))throw new IllegalArgumentException("plan line");
   if(n.length>MAX_KEYBOARD_LINES&&k[i].length!=0)throw new IllegalArgumentException("compact plan requires no keyboard keys");
   last=n[i];total+=k[i].length;bytes+=b[i].length+5;
   keys[i]=k[i].clone();expected[i]=b[i].clone();
   for(long mask:keys[i])if(mask<=0||mask>=(1L<<40)||Long.bitCount(mask&~1L)!=1)throw new IllegalArgumentException("key mask");
  }
  if(total>10000||bytes>16000)throw new IllegalArgumentException("plan bound");
 }
 int completed(){return line;}
 int count(){return numbers.length;}
 long chord(){return chord;}
 String prefix(){return generation+":"+request+":";}
 String progress(long current){return prefix()+"BUSY:"+current+":"+line+":"+count();}
 // Return true only after all numbered lines match the actual ROM output.
 boolean step(NativeMachine m){
  if(fast!=null)return stepFast(m);
  long n=Math.min(NativeMachine.MAX_BATCH_GRIDS,left);
  require(n>0,"empty workshop batch");
  require(m.advance(n)==n,"partial workshop advance");
  left-=n;if(left!=0)return false;
  if(phase==0){phase=1;key=0;chord=keys[line][key];left=20*SCAN;return false;}
  if(phase==1){phase=2;chord=0;left=12*SCAN;return false;}
  if(phase==2){
   if(++key<keys[line].length){phase=1;chord=keys[line][key];left=20*SCAN;}
   else{phase=3;left=120*SCAN;}
   return false;
  }
  Map<Integer,byte[]> actual=normalize(m.workshopListing());
  require(actual.size()==line+1,"unexpected numbered line count");
  for(int i=0;i<=line;i++)require(Arrays.equals(actual.get(numbers[i]),expected[i]),"ROM rejected or changed line "+numbers[i]);
  ++line;if(line==numbers.length)return true;
  phase=1;key=0;chord=keys[line][key];left=20*SCAN;return false;
 }
 private boolean stepFast(NativeMachine m){
  if(fastPhase==10){
   if(m.tapeActive()){require(m.time()<fastDeadline,"Workshop LOAD timeout");require(m.advance(NativeMachine.MAX_BATCH_GRIDS)==NativeMachine.MAX_BATCH_GRIDS,"Workshop load batch");return false;}
   long[] t=m.tapeStatus();require(t[0]==2&&t[5]+t[6]==fast.image.length,"Workshop LOAD exact transfer");
   fastPhase=11;left=120*SCAN;return false;
  }
  long n=Math.min(NativeMachine.MAX_BATCH_GRIDS,left);require(n>0&&m.advance(n)==n,"Workshop advance");
  left-=n;if(left!=0)return false;
  if(fastPhase<8){
   chord=(fastPhase%2==0)?LOAD_KEYS[fastPhase/2]:0;
   left=(fastPhase%2==0?9:10)*SCAN;++fastPhase;return false;
  }
  if(fastPhase==8){chord=0;left=35*SCAN;++fastPhase;return false;}
  if(fastPhase==9){require(m.loadReady(),"Workshop LOAD preparation");m.startWorkshopTape(fast.image);fastDeadline=m.time()+5*NativeMachine.GRID_HZ;fastPhase=10;return false;}
  require(fastPhase==11&&Arrays.equals(m.workshopListing(),fast.records),"Workshop raw record identity");
  line=count();return true;
 }
 static Map<Integer,byte[]> normalize(byte[] listing){
  Map<Integer,byte[]> lines=new LinkedHashMap<>();
  for(int p=0;p<listing.length;){
   int number=(listing[p]&255)*256+(listing[p+1]&255),len=(listing[p+2]&255)+256*(listing[p+3]&255),end=p+4+len;
   require(end<=listing.length&&listing[end-1]==0x76,"line record");
   ByteArrayOutputStream out=new ByteArrayOutputStream();boolean quote=false,rem=false;
   for(int i=p+4;i<end-1;i++){
    int b=listing[i]&255;boolean literal=quote||rem;
    if(!literal&&b==0x7e){require(i+5<end-1,"number marker");i+=5;continue;}
    if(b!=0||literal)out.write(b);
    if(!rem&&b==11)quote=!quote;
    if(!quote&&b==0xea)rem=true;
   }
   lines.put(number,out.toByteArray());p=end;
  }
  return lines;
 }

}
