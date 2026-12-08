package com.zx81fold.emulator;
import java.util.*;
import java.io.ByteArrayOutputStream;

/** W4H bounded Workshop-only external image builder. No access to live RAM. */
final class WorkshopFast {
 static final class Unsupported extends IllegalArgumentException {
  final int line; final String reason;
  Unsupported(String s){this(s,0,"SYNTAX_OR_UNSUPPORTED");}
  Unsupported(String s,int line,String reason){super(s);this.line=line;this.reason=reason;}
  Unsupported atLine(int n){return new Unsupported(getMessage(),n,reason);}
  String diagnostic(){return line>=1&&line<=9999?line+":"+reason:"";}
 }
 static final int PRINT=245,LET=241,GOTO=236,REM=234,CLS=251,RUN=247,STOP=227,RETURN=254;
 static final int QUOTE=11,SEMI=25,COMMA=26,AT=193;
 static final long SCAN=256680L;
 static final int MAX_RECORD_BYTES=15000; // qualified template/workspace envelope, unchanged
 final byte[] records,image; final int count;
 WorkshopFast(byte[] records,byte[] image,int count){this.records=records;this.image=image;this.count=count;}
 static void need(boolean b){if(!b)throw new Unsupported("listing outside fast syntax subset");}
 static int u(byte b){return b&255;}
 static boolean digit(int b){return b>=28&&b<=37;}
 static boolean letter(int b){return b>=38&&b<=63;}
 static final class Parser {
  final byte[] in;final ByteArrayOutputStream out=new ByteArrayOutputStream();final NativeMachine m;final Map<String,byte[]> cache;
  int p;
  Parser(byte[] b,NativeMachine m,Map<String,byte[]> cache){in=b;this.m=m;this.cache=cache;}
  int peek(){return p<in.length?u(in[p]):-1;}
  void take(){need(p<in.length);out.write(u(in[p++]));}
  void expect(int b){need(peek()==b);take();}
  void literal(){
   expect(QUOTE);while(peek()!=QUOTE){int b=peek();need(b>=0&&b!=118&&b!=126&&b!=127);take();}take();
  }
  // Simple numeric names may be long; string and array names are one letter.
  int identifier(){int start=p;need(letter(peek()));take();while(letter(peek())||digit(peek()))take();return p-start;}
  int name(){
   int len=identifier();
   if(peek()==13){need(len==1);take();return -1;} // single letter + $
   return len;
  }
  void subscripts(int depth){
   need(depth<16);expect(16);need(expr(depth+1)==NUM);
   while(peek()==COMMA){take();need(expr(depth+1)==NUM);}
   expect(17);
  }
  // A slicer is empty, a numeric index, or optional start TO optional end.
  // Only a string variable's first group may contain comma-separated indices.
  void stringGroup(int depth,boolean array){
   need(depth<16);expect(16);
   if(array&&peek()!=17&&peek()!=223){
    need(expr(depth+1)==NUM);
    while(peek()==COMMA){
     take();
     need(peek()!=17);
     if(peek()==223)break;
     need(expr(depth+1)==NUM);
    }
   }else if(peek()!=17&&peek()!=223)need(expr(depth+1)==NUM);
   if(peek()==223){take();if(peek()!=17)need(expr(depth+1)==NUM);}
   expect(17);
  }
  int slices(int depth){
   while(peek()==16)stringGroup(depth,false);
   return STR;
  }
  int variable(int depth){
   need(depth<16);int len=name();
   if(len<0){
    if(peek()==16)stringGroup(depth,true);
    return slices(depth);
   }
   if(peek()==16){need(len==1);subscripts(depth);}
   return NUM;
  }
  void numeric(){
   StringBuilder s=new StringBuilder();int digits=0,dots=0;
   while(digit(peek())||peek()==27){int b=peek();if(b==27){dots++;s.append('.');}else{digits++;s.append((char)('0'+b-28));}take();}
   need(digits>0&&dots<=1);
   // Stock DEC-TO-FP supports E-format literals.
   if(peek()==42){
    take();s.append('E');
    if(peek()==21||peek()==22){s.append(peek()==21?'+':'-');take();}
    int start=s.length();
    while(digit(peek())){s.append((char)('0'+peek()-28));take();}
    need(s.length()>start);
   }
   need(s.length()<=24);
   String n=s.toString();byte[] value=cache.get(n);
   if(value==null){need(cache.size()<512);value=m.workshopDecimal(n);need(value!=null&&value.length==5);cache.put(n,value);}
   out.write(126);out.writeBytes(value);
  }
  // Typed, bounded expression parser. Numeric arithmetic and comparisons,
  // and the string operands needed for keyboard comparisons. No implicit
  // acceptance of unknown statements, string assignments or functions.
  static final int NUM=1,STR=2;
  static final int INKEY=65,THEN=222,IF=250,GOSUB=237,PLOT=246,UNPLOT=252;
  boolean compare(int b){return b==18||b==19||b==20||b==219||b==220||b==221;}
  int atom(int depth){
   need(depth<16);
   if(peek()==21||peek()==22){take();need(power(depth+1)==NUM);return NUM;}
   if(peek()==16){take();int t=expr(depth+1);expect(17);return t==STR?slices(depth):t;}
   if(peek()==QUOTE){literal();return slices(depth);}
   if(peek()==INKEY){take();return slices(depth);}
   if(peek()==64||peek()==66){take();return NUM;} // RND, PI
   // Stock tokens C4..D6: functions other than NOT.
   int f=peek();
   if(f>=196&&f<=214){
    take();
    int expected=(f==196||f==197||f==198)?STR:NUM; // CODE, VAL, LEN
    need(atom(depth+1)==expected);
    return f==213||f==214?STR:NUM; // STR$, CHR$
   }
   if(digit(peek())||peek()==27){numeric();return NUM;}
   return variable(depth);
  }
  int power(int depth){
   need(depth<16);
   int t=atom(depth);
   if(peek()==216){need(t==NUM);take();need(power(depth+1)==NUM);}
   return t;
  }
  int product(int depth){
   int t=power(depth);while(peek()==23||peek()==24){need(t==NUM);take();need(power(depth)==NUM);}return t;
  }
  int sum(int depth){
   int t=product(depth);
   while(peek()==21||peek()==22){
    int op=peek();take();int rhs=product(depth);
    need(t==rhs&&(op==21||t==NUM)); // string concatenation only with +
   }
   return t;
  }
  int comparison(int depth){
   int t=sum(depth);
   if(compare(peek())){take();need(sum(depth)==t);return NUM;}
   return t;
  }
  int logicalNot(int depth){
   need(depth<16);
   if(peek()==215){take();need(logicalNot(depth+1)==NUM);return NUM;}
   return comparison(depth);
  }
  int logicalAnd(int depth){
   int t=logicalNot(depth);
   while(peek()==218){take();need(logicalNot(depth)==NUM);} // result retains left type
   return t;
  }
  int expr(int depth){
   int t=logicalAnd(depth);
   while(peek()==217){need(t==NUM);take();need(logicalAnd(depth)==NUM);}
   return t;
  }
  void numberExpr(){need(expr(0)==NUM);}
  void printItem(){
   if(peek()==AT){take();numberExpr();expect(COMMA);numberExpr();}
   else if(peek()==194){take();numberExpr();} // TAB
   else if(peek()!=-1&&peek()!=SEMI&&peek()!=COMMA)expr(0); // empty item
  }
  void statement(int depth){
   need(depth<8);int cmd=peek();take();
   if(cmd==PRINT||cmd==225){ // PRINT / LPRINT
    printItem();while(peek()==SEMI||peek()==COMMA){take();printItem();}
   }else if(cmd==LET){int type=variable(0);expect(20);
    if(peek()==-1)throw new Unsupported("Expected an expression after =",0,"MISSING_EXPRESSION");
    need(expr(0)==type);
   }
   else if(cmd==233){int len=name();need(len==1||len==-1);subscripts(0);} // DIM
   else if(cmd==235){ // FOR single-letter control variable
    need(identifier()==1);expect(20);numberExpr();expect(223);numberExpr();
    if(peek()==224){take();numberExpr();}
   }else if(cmd==243){need(identifier()==1);} // NEXT
   else if(cmd==238){variable(0);} // INPUT
   else if(cmd==GOTO||cmd==GOSUB||cmd==242){numberExpr();} // PAUSE
   else if(cmd==PLOT||cmd==UNPLOT||cmd==244){numberExpr();expect(COMMA);numberExpr();} // POKE
   else if(cmd==239||cmd==248){need(expr(0)==STR);} // LOAD / SAVE
   else if(cmd==RUN||cmd==240||cmd==226||cmd==249){if(peek()!=-1)numberExpr();} // LIST / LLIST / RAND
   else if(cmd==IF){numberExpr();expect(THEN);statement(depth+1);}
   else if(cmd==REM){while(peek()!=-1){need(peek()!=118&&peek()!=126&&peek()!=127);take();}}
   else if(cmd==CLS||cmd==STOP||cmd==RETURN||cmd==228||cmd==229||cmd==230||cmd==231||cmd==232||cmd==253||cmd==255){/* no args: SLOW FAST NEW SCROLL CONT CLEAR COPY */}
   else throw new Unsupported("statement outside fast syntax subset");
  }
  byte[] parse(){
   statement(0);need(peek()==-1);out.write(118);return out.toByteArray();
  }
 }
 static int word(byte[] p,int a){int i=a-0x4009;return u(p[i])+256*u(p[i+1]);}
 static void word(byte[] p,int a,int v){need(v>=0&&v<=65535);int i=a-0x4009;p[i]=(byte)v;p[i+1]=(byte)(v>>8);}
 static WorkshopFast build(NativeMachine m,int[] numbers,byte[][] expected){
  ByteArrayOutputStream out=new ByteArrayOutputStream();Map<String,byte[]> cache=new HashMap<>();
  for(int i=0;i<numbers.length;i++){
   int n=numbers[i];need(n>=1&&n<=9999);
   try {
    byte[] b=new Parser(expected[i],m,cache).parse();
    if(b.length>512)throw new Unsupported("Compiled line exceeds limit",0,"LINE_LIMIT");
    if(out.size()+4+b.length>MAX_RECORD_BYTES)throw new Unsupported("Compiled listing exceeds limit",0,"PROGRAM_LIMIT");
    out.write(n>>8);out.write(n&255);out.write(b.length&255);out.write(b.length>>8);out.writeBytes(b);
   }catch(Unsupported rejected){throw rejected.atLine(n);}
  }
  byte[] records=out.toByteArray(),base=WorkshopTemplate.image();
  need(records.length<=MAX_RECORD_BYTES&&base.length==923);
  int d=word(base,0x400c),e=word(base,0x4014),offset=0x407d-0x4009,end=d-0x4009,delta=records.length-(end-offset);
  need(d==0x408a&&e==0x43a4&&end<=base.length);
  byte[] image=new byte[base.length+delta];need(image.length<=16375);
  System.arraycopy(base,0,image,0,offset);System.arraycopy(records,0,image,offset,records.length);System.arraycopy(base,end,image,offset+records.length,base.length-end);
  for(int a:new int[]{0x400c,0x400e,0x4010,0x4012,0x4014,0x4016,0x4018,0x401a,0x401c,0x401f,0x4029,0x4030}){
   int v=word(base,a);word(image,a,v>=d&&v<=e+210?v+delta:v);
  }
  need(word(image,0x400c)==0x407d+records.length&&word(image,0x4014)==0x4009+image.length&&word(image,0x4010)<word(image,0x4014));
  return new WorkshopFast(records,image,numbers.length);
 }
}
