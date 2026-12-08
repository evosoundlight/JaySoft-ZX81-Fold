package com.zx81fold.emulator;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Base64;
import java.util.concurrent.ScheduledThreadPoolExecutor;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;

/** One machine owner; a replaceable immutable picture mailbox, never a frame queue. */
public final class NativeVideoWorker implements AutoCloseable {
    private final ScheduledThreadPoolExecutor executor = new ScheduledThreadPoolExecutor(1);
    private final AtomicBoolean closing = new AtomicBoolean();
    private volatile String mailbox = "0:0:-";
    private NativeMachine machine;
    private boolean running, failed, signal;
    private final long[] keySources = new long[3];
    private long appliedKeys;
    private static final long KEY_MASK = (1L << 40) - 1;
    private final java.util.concurrent.atomic.AtomicInteger queuedKeys = new java.util.concurrent.atomic.AtomicInteger();
    private long epoch = 1, version, sequence, deadline;
    private volatile String tapeMailbox = "0:0:0:0:0:0:1:0:0:0";
    private long tapeRequest;
    // Optional monitor queue. Never block the native owner on audio playback.
    private final java.util.ArrayDeque<byte[]> earQueue=new java.util.ArrayDeque<>();
    private long earRequest;
    private synchronized void clearEar(){earQueue.clear();earRequest=0;}
    private synchronized void publishEar(byte[] pcm){
        if(pcm.length==0)return;
        if(earRequest!=tapeRequest){earQueue.clear();earRequest=tapeRequest;}
        if(earQueue.size()>=12)earQueue.removeFirst();
        earQueue.addLast(pcm);
    }
    public synchronized String earAudio(long request){
        if(request!=earRequest||earQueue.isEmpty())return "";
        java.io.ByteArrayOutputStream pcm=new java.io.ByteArrayOutputStream();
        while(!earQueue.isEmpty()){byte[] b=earQueue.removeFirst();pcm.write(b,0,b.length);}
        return Base64.getEncoder().encodeToString(pcm.toByteArray());
    }
    // BC02 measurement-only: owner-local counters, immutable report for UI.
    private volatile String performanceReport="Collecting...";
    private final java.util.function.LongSupplier ownerCpuClock;
    private long perfStart,perfGrids,perfBatches,perfAdvance,perfPicture,perfFrames;
    private long perfCpu,perfCpuWall,perfCpuSamples;
    private long perfLoopCpu,perfIngestCpu,perfStageSamples,perfCoreSamples,perfEndpointChanges;
    private int perfLastCore=-1;
    private final java.util.TreeMap<Integer,Integer> perfCores=new java.util.TreeMap<>();
    private void resetStagePerformance(){
        perfLoopCpu=perfIngestCpu=perfStageSamples=perfCoreSamples=perfEndpointChanges=0;
        perfLastCore=-1;perfCores.clear();
    }
    private void sampleCore(long core){
        if(core<0||core>4095)return;
        int id=(int)core;perfCores.merge(id,1,Integer::sum);++perfCoreSamples;perfLastCore=id;
    }
    private String stageReport(){
        String stage=perfStageSamples==perfBatches?String.format(java.util.Locale.ROOT,
            "\nStep/pack CPU %.1f ms\nComposite CPU %.1f ms",perfLoopCpu/1e6/perfStageSamples,perfIngestCpu/1e6/perfStageSamples):"\nStage CPU unavailable";
        StringBuilder cores=new StringBuilder();
        for(var entry:perfCores.entrySet()){
            if(cores.length()>0)cores.append(' ');
            cores.append(entry.getKey()).append(':').append(Math.round(100.0*entry.getValue()/perfCoreSamples)).append('%');
        }
        return stage+"\nCore endpoints "+(cores.length()==0?"unavailable":cores.toString())+
            "\nEndpoint changes "+perfEndpointChanges+" | "+frequencySample(perfLastCore);
    }
    // One best-effort sysfs read per reporting window, not in native advance.
    // Policy frequency can be inaccessible and is not a measured CPU cycle rate.
    private static String frequencySample(int core){
        if(core<0)return "freq unavailable";
        String path="/sys/devices/system/cpu/cpu"+core+"/cpufreq/scaling_cur_freq";
        try(java.io.FileInputStream in=new java.io.FileInputStream(path)){
            byte[] b=new byte[32];int n=in.read(b);
            if(n<=0||n==b.length)return "freq unavailable";
            long khz=Long.parseLong(new String(b,0,n,java.nio.charset.StandardCharsets.US_ASCII).trim());
            return khz>0?"C"+core+" "+Math.round(khz/1000.0)+" MHz sample":"freq unavailable";
        }catch(java.io.IOException|SecurityException|NumberFormatException ex){return "C"+core+" freq unavailable";}
    }
    public String performanceReport(){return performanceReport;}
    private void resetPerformance(){
        perfStart=perfGrids=perfBatches=perfAdvance=perfPicture=perfFrames=0;
        perfCpu=perfCpuWall=perfCpuSamples=0;
        resetStagePerformance();
        performanceReport="Collecting...";
    }
    private void samplePerformance(long begin,long end,long grids,long advance,long picture,boolean frame,long cpu,long[] stage){
        if(perfStart==0)perfStart=begin;
        perfGrids+=grids;perfAdvance+=advance;perfPicture+=picture;
        ++perfBatches;if(frame)++perfFrames;
        if(cpu>=0){perfCpu+=cpu;perfCpuWall+=advance;++perfCpuSamples;}
        if(stage!=null&&stage.length==5&&stage[4]==grids){
            if(stage[0]>=0&&stage[1]>=0){perfLoopCpu+=stage[0];perfIngestCpu+=stage[1];++perfStageSamples;}
            sampleCore(stage[2]);sampleCore(stage[3]);
            if(stage[2]>=0&&stage[3]>=0&&stage[2]!=stage[3])++perfEndpointChanges;
        }
        long span=end-perfStart;
        if(span<2_000_000_000L)return;
        double seconds=span/1e9;
        String report=String.format(java.util.Locale.ROOT,
          "BC02 | %.0f%% speed\n%.2f Mgrid/s | %.1f pub/s\nAdvance %.1f ms/batch\nPicture %.1f ms/batch\nOwner %.0f%% elapsed busy",
          100.0*perfGrids/(NativeMachine.GRID_HZ*seconds),perfGrids/seconds/1e6,perfFrames/seconds,
          perfAdvance/1e6/perfBatches,perfPicture/1e6/perfBatches,
          100.0*(perfAdvance+perfPicture)/span);
        performanceReport=report+(perfCpuSamples==perfBatches?String.format(java.util.Locale.ROOT,"\nAdvance CPU %.1f ms\nOff CPU ~%.1f ms",perfCpu/1e6/perfCpuSamples,Math.max(0,perfCpuWall-perfCpu)/1e6/perfCpuSamples):"\nCPU clock unavailable")+stageReport();
        perfStart=end;perfGrids=perfBatches=perfAdvance=perfPicture=perfFrames=0;
        perfCpu=perfCpuWall=perfCpuSamples=0;
        resetStagePerformance();
    }
    private volatile String loadReport = "No completed LOAD measurement.";
    private long profileBegin,profileAdvance,profilePicture,profileStatus,profileBatches,profileFrames;
    private int profileSpeed;
    private boolean profileInterrupted;
    public String loadReport(){return loadReport;}
    private void clearProfile(){
        profileBegin=profileAdvance=profilePicture=profileStatus=profileBatches=profileFrames=0;
        profileInterrupted=false;profileSpeed=speed;
        loadReport="No completed LOAD measurement.";
    }
    private void finishProfile(){
        long elapsed=System.nanoTime()-profileBegin;
        long[] p=machine.tapeProfile(),t=machine.tapeStatus();
        double seconds=elapsed/1e9,nominal=(t[4]-t[1])/13000000.0;
        double other=Math.max(0,elapsed-profileAdvance-profilePicture-profileStatus)/1e9;
        loadReport=String.format(java.util.Locale.ROOT,
          "LOAD REPORT | %s%s\nWall: %.2f s | nominal: %.2f s\nEffective: %.3fx | %.3f Mgrid/s\nNative step + packing: %.2f s\nComposite: %.2f s\nAdvance incl. JNI: %.2f s\nPicture JNI + Base64: %.2f s\nStatus: %.2f s\nOther / pacing / waits: %.2f s\nBatches: %d | pictures: %d\nMeasured grids: %d | ROM writes: %d | direct bytes: %d",
          profileSpeed==0?"TURBO": "NORMAL",profileInterrupted?" (interrupted / changed)":"",
          seconds,nominal,nominal/seconds,p[2]/seconds/1e6,
          p[0]/1e9,p[1]/1e9,profileAdvance/1e9,profilePicture/1e9,profileStatus/1e9,other,
          profileBatches,profileFrames,p[2],t[5],t[6]);
        System.out.println("F037F1 "+loadReport.replace('\n',';'));
    }
    // Separate immutable SAVE mailbox; request is unique within this owner.
    // state:epoch:request:mode:arm:time:finish:pulses:base64name:held
    private volatile String recordMailbox="0:1:0:1:0:0:0:0::0";
    private volatile String recordFile="";
    private int recState,recRate=1;
    private long recRequest;
    private boolean recHold;
    private String recName="";
    private final java.util.ArrayDeque<byte[]> micQueue=new java.util.ArrayDeque<>();
    private long micRequest;
    private boolean recordBusy(){return recState==1||recState==2||recState==6;}
    private synchronized void clearMic(){micQueue.clear();micRequest=0;}
    private synchronized void publishMic(byte[] b){
        if(b.length==0)return;
        if(micRequest!=recRequest){micQueue.clear();micRequest=recRequest;}
        if(micQueue.size()>=12)micQueue.removeFirst();
        micQueue.addLast(b);
    }
    public synchronized String micAudio(long request){
        if(request!=micRequest||micQueue.isEmpty())return "";
        java.io.ByteArrayOutputStream pcm=new java.io.ByteArrayOutputStream();
        while(!micQueue.isEmpty()){byte[] b=micQueue.removeFirst();pcm.write(b,0,b.length);}
        return Base64.getEncoder().encodeToString(pcm.toByteArray());
    }
    public String recordStatus(){return recordMailbox;}
    // Request and epoch accompany the immutable completed recording.
    public String recordedFile(){return recordFile;}
    private void clearRecord(){
        recState=0;recRate=speed;recHold=false;recName="";recordFile="";clearMic();
        recordMailbox="0:"+epoch+":"+recRequest+":"+speed+":0:0:0:0::0";
    }
    private void reportRecord(long[] a){
        int next=(int)a[0];
        if(next==1&&recState!=1){
            ++recRequest;recRate=speed;recHold=false;recordFile="";clearMic();clearKeysOnOwner();
            recName=Base64.getEncoder().encodeToString(machine.recordBytes(true));
        }
        if(next==3&&recState!=3){
            byte[] data=machine.recordBytes(false);
            if(data.length<13||data.length>16375)throw new IllegalStateException("recorded payload");
            recordFile=epoch+":"+recRequest+":"+recName+":"+Base64.getEncoder().encodeToString(data);
        }
        if(next!=2)clearMic();
        recState=next;
        recordMailbox=recState+":"+epoch+":"+recRequest+":"+(recState==1?speed:recRate)+":"+a[1]+":"+a[2]+":"+a[3]+":"+a[4]+":"+recName+":"+(recHold?1:0);
    }
    public void recordStart(long generation,long request){
        command(()->{
            if(generation!=epoch||request!=recRequest||recState!=1||!running||modalPauses!=0)return;
            recRate=speed;recHold=false;clearKeysOnOwner();clearMic();
            if(!machine.recordStart(recRate==1))return;
            reportRecord(machine.recordStatus());applyPause();
        });
    }
    public void recordCancel(long generation,long request){
        command(()->{
            if(generation!=epoch||request!=recRequest||(recState!=1&&recState!=2))return;
            if(!machine.recordCancel())return;
            recHold=false;clearKeysOnOwner();clearMic();reportRecord(machine.recordStatus());applyPause();
        });
    }
    public void recordHold(boolean hold,long generation,long request){
        command(()->{
            if(generation!=epoch||request!=recRequest||recState!=2||recHold==hold)return;
            recHold=hold;reportRecord(machine.recordStatus());applyPause();
        });
    }
    private int speed=1, prep=-1;
    private byte[] cueData,cueName;
    private long prepAt, prepDeadline;
    private boolean tapeHold;
    // Owner-thread pause reasons are independent: releasing one cannot release another.
    private static final int PROGRAM_PAUSE=1;
    private int modalPauses;
    private WorkshopEntry workshopEntry;
    private volatile String workshopWriteMailbox="";
    public String workshopWriteResult(){return workshopWriteMailbox;}
    private boolean canAdvance(){return running&&!tapeHold&&!recHold&&recState!=1&&modalPauses==0;}
    private void applyPause(){clearEar();clearMic();machine.pause(!canAdvance());restartPacing();}
    private static final long SCAN=256680L;
    private static final long[] LOAD_KEYS={1L<<33,1L|(1L<<25),1L|(1L<<25),1L<<30};
    private static final long PERIOD = 20_000_000L;
    public NativeVideoWorker(byte[] rom) {this(rom,()->-1L);}
    public NativeVideoWorker(byte[] rom,java.util.function.LongSupplier ownerCpuClock) {
        this.ownerCpuClock=java.util.Objects.requireNonNull(ownerCpuClock);
        byte[] image = rom.clone();
        executor.setRemoveOnCancelPolicy(true);
        executor.setExecuteExistingDelayedTasksAfterShutdownPolicy(false);
        executor.execute(() -> {
            try {
                machine = NativeMachine.open(image);
                publish("-");
            } catch (Throwable e) { fault(e); }
        });
    }
    // UI/bridge reads only immutable published data; never touches the machine.
    public String poll(String previous) {
        String current = mailbox;
        int colon = current.indexOf(':');
        return current.substring(0, colon).equals(previous) ? "" : current;
    }
    private void publish(String payload) { mailbox = (++version) + ":" + epoch + ":" + payload; }
    private void fault(Throwable e) {
        if(workshopEntry!=null){WorkshopEntry job=workshopEntry;workshopEntry=null;workshopWriteMailbox=job.prefix()+"FAILED:"+epoch+":"+job.completed()+":"+job.count();}
        clearEar();clearMic();recordFile="";recordMailbox="5:"+epoch+":"+recRequest+":"+recRate+":0:0:0:0::0";failed = true; running = false;
        tapeMailbox="4:0:0:0:0:0:0:"+epoch+":"+tapeRequest+":0";
        if (machine != null) {
            try { machine.close(); } finally { machine = null; }
        }
        publish("!");
        System.err.println("ZX81 native video fault: " + e);
    }
    private void command(Runnable action) {
        if (closing.get()) return;
        try { executor.execute(() -> {
            if (closing.get() || failed || machine == null) return;
            try { action.run(); } catch (Throwable e) { fault(e); }
        }); } catch (java.util.concurrent.RejectedExecutionException ignored) { }
    }
    private java.util.concurrent.ScheduledFuture<?> pending;
    private void cancelTick() {
        if (pending != null) pending.cancel(false);
        pending = null;
    }
    public void setRunning(boolean value) {
        command(() -> {
            if (value == running) return;
            if(profileBegin!=0&&machine.tapeActive())profileInterrupted=true;
            running = value;
            if(prep<0)clearKeysOnOwner();
            applyPause();
        });
    }
    public void setProgrammingPaused(boolean value) {
        command(()->{
            int next=value?modalPauses|PROGRAM_PAUSE:modalPauses&~PROGRAM_PAUSE;
            if(next==modalPauses)return;
            if(profileBegin!=0&&machine.tapeActive())profileInterrupted=true;
            modalPauses=next;
            // Preserve automatic LOAD preparation's current matrix chord.
            if(prep<0)clearKeysOnOwner();
            applyPause();
        });
    }
    // Sources: touch keyboard, physical keyboard, KustomKeys. Each supplies its
    // complete 40-switch mask. Overlapping ownership is combined, never toggled.
    // All updates run between bounded machine batches on the sole owner.
    public void keys(int source, long mask, long generation) {
        if (source < 0 || source >= keySources.length || (mask & ~KEY_MASK) != 0 || closing.get()) return;
        if (queuedKeys.incrementAndGet() > 256) {
            queuedKeys.decrementAndGet();
            command(() -> fault(new IllegalStateException("keyboard queue overflow")));
            return;
        }
        try {
            executor.execute(() -> {
                try {
                    if (closing.get() || failed || machine == null || !canAdvance() || workshopEntry!=null || prep>=0 || machine.tapeActive() || recordBusy() || generation != epoch) return;
                    keySources[source] = mask;
                    long combined = keySources[0] | keySources[1] | keySources[2];
                    long changed = appliedKeys ^ combined;
                    for (int i=0;i<40;i++) if ((changed & (1L<<i)) != 0)
                        machine.key(i/5,i%5,(combined & (1L<<i)) != 0);
                    appliedKeys = combined;
                } catch (Throwable e) { fault(e); }
                finally { queuedKeys.decrementAndGet(); }
            });
        } catch (java.util.concurrent.RejectedExecutionException e) { queuedKeys.decrementAndGet(); }
    }
    private void clearKeysOnOwner() {
        java.util.Arrays.fill(keySources,0);
        appliedKeys=0;
        machine.clearKeys();
    }
    public void releaseKeys() { command(()->{if(prep<0)clearKeysOnOwner();}); }
    // One immutable request/result mailbox. No synchronous WebView RAM access.
    private volatile String workshopMailbox="";
    public String workshopResult(){return workshopMailbox;}
    public void workshopRead(long generation,long request){
        if(generation<=0||request<=0)return;
        command(()->{
            String prefix=generation+":"+request+":";
            if(generation!=epoch){workshopMailbox=prefix+"STALE:";return;}
            if(workshopEntry!=null||prep>=0||machine.tapeActive()||recordBusy()){workshopMailbox=prefix+"BUSY:";return;}
            try {
                byte[] data=machine.workshopListing();
                workshopMailbox=prefix+"OK:"+Base64.getEncoder().encodeToString(data);
            }catch(IllegalStateException invalid){workshopMailbox=prefix+"UNAVAILABLE:";}
        });
    }
    // Export the editor's compiled image on the same machine owner, without
    // resetting, loading, recording, or altering the live machine.
    private volatile String workshopExportMailbox="";
    public String workshopExportResult(){return workshopExportMailbox;}
    public void workshopExport(long generation,long request,int[] numbers,long[][] keys,byte[][] expected){
        final WorkshopEntry plan;
        try{plan=new WorkshopEntry(generation,request,numbers,keys,expected,true);}
        catch(IllegalArgumentException invalid){command(()->workshopExportMailbox=generation+":"+request+":INVALID:");return;}
        command(()->{
            String prefix=plan.prefix();
            if(generation!=epoch){workshopExportMailbox=prefix+"STALE:";return;}
            if(workshopEntry!=null||prep>=0||machine.tapeActive()||recordBusy()){workshopExportMailbox=prefix+"BUSY:";return;}
            try{
                plan.prepareFast(machine);
                byte[] image=plan.exportImage();
                workshopExportMailbox=prefix+"OK:"+Base64.getEncoder().encodeToString(image);
            }catch(WorkshopFast.Unsupported rejected){workshopExportMailbox=prefix+"UNSUPPORTED:"+rejected.diagnostic();}
            catch(IllegalArgumentException|IllegalStateException unsupported){workshopExportMailbox=prefix+"UNSUPPORTED:";}
        });
    }
    // Explicit full-program replacement; caller must obtain confirmation before
    // invoking this future UI operation. Validate and copy the complete plan
    // before enqueuing anything destructive.
    public void workshopReplace(long generation,long request,int[] numbers,long[][] keys,byte[][] expected){workshopReplace(generation,request,numbers,keys,expected,false);}
    public void workshopReplace(long generation,long request,int[] numbers,long[][] keys,byte[][] expected,boolean fast){
        final WorkshopEntry plan;
        try{plan=new WorkshopEntry(generation,request,numbers,keys,expected,fast);}
        catch(IllegalArgumentException invalid){command(()->{if(workshopEntry==null)workshopWriteMailbox=generation+":"+request+":INVALID:";});return;}
        command(()->{
            if(workshopEntry!=null)return; // preserve active request mailbox
            if(generation!=epoch){workshopWriteMailbox=plan.prefix()+"STALE:";return;}
            if(!canAdvance()||prep>=0||machine.tapeActive()||recordBusy()){workshopWriteMailbox=plan.prefix()+"BUSY_REJECTED:";return;}
            // All compilation and bounded syntax validation precede reset.
            if(fast){
                try{plan.prepareFast(machine);}
                catch(WorkshopFast.Unsupported rejected){workshopWriteMailbox=plan.prefix()+"UNSUPPORTED:"+rejected.diagnostic();return;}
                catch(IllegalArgumentException|IllegalStateException unsupported){workshopWriteMailbox=plan.prefix()+"UNSUPPORTED:";return;}
            }
            clearKeysOnOwner();clearEar();clearProfile();machine.coldReset();
            recState=0;recHold=false;sequence=0;signal=false;++epoch;
            clearRecord();publish("-");reportTape(-1);
            workshopEntry=plan;workshopWriteMailbox=plan.progress(epoch);
            machine.pause(!canAdvance());restartPacing();
        });
    }
    public void workshopCancel(long generation,long request){
        command(()->{if(workshopEntry!=null&&workshopEntry.generation==generation&&workshopEntry.request==request)endWorkshop("CANCELLED");});
    }
    private void endWorkshop(String result){
        WorkshopEntry job=workshopEntry;if(job==null)return;
        workshopEntry=null;clearKeysOnOwner();
        if(job.isFast()){
            if(machine.tapeActive())machine.stopTape();
            // Workshop transport never publishes cassette progress or audio.
            // Clear completed/stopped transport state from the deck-facing mailbox.
            long[] t=machine.tapeStatus();
            tapeMailbox="0:0:0:0:0:0:"+speed+":"+epoch+":"+tapeRequest+":0";
        }
        workshopWriteMailbox=job.prefix()+result+":"+epoch+":"+job.completed()+":"+job.count();
        restartPacing();
    }
    private void workshopTick(){
        WorkshopEntry job=workshopEntry;
        long mask=job.chord(),changed=appliedKeys^mask;
        for(int i=0;i<40;i++)if((changed&(1L<<i))!=0)machine.key(i/5,i%5,(mask&(1L<<i))!=0);
        appliedKeys=mask;
        try{
            boolean done=job.step(machine);
            if(done){endWorkshop("OK");return;}
            workshopWriteMailbox=job.progress(epoch);
        }catch(IllegalStateException mismatch){
            System.err.println("Workshop stopped: "+mismatch.getMessage());
            reportRecord(machine.recordStatus());endWorkshop("FAILED");return;
        }
        schedule(0);
    }
    public String tapeStatus(){return tapeMailbox;}
    private void reportTape(int override){
        long[] t=machine.tapeStatus();
        tapeMailbox=(override>=0?override:t[0])+":"+t[1]+":"+t[2]+":"+t[3]+":"+t[4]+":"+t[5]+":"+speed+":"+epoch+":"+tapeRequest+":"+t[6];
    }
    private void restartPacing(){
        resetPerformance();
        cancelTick();deadline=System.nanoTime();
        if(canAdvance())schedule(0);
    }
    public void tapeSpeed(int value){
        if(value!=1&&value!=0)return;
        command(()->{if(workshopEntry!=null||prep>=0||machine.tapeActive()||tapeHold||recState==2||recState==6)return;speed=value;reportTape(-1);if(recState==1){recRate=speed;reportRecord(machine.recordStatus());}restartPacing();});
    }
    public void playTape(byte[] data,byte[] name,boolean automatic,long generation,long request){
        if(data==null||name==null||data.length<13||data.length>16375||name.length<1||name.length>128)return;
        byte[] d=data.clone(),n=name.clone();
        command(()->{
            if(workshopEntry!=null||generation!=epoch||prep>=0||machine.tapeActive()||tapeHold||recordBusy())return;
            tapeRequest=request;
            if(!canAdvance()){reportTape(7);return;}
            // Validate before any automatic keyboard preparation.
            if(0x4009+d.length!=((d[11]&255)|((d[12]&255)<<8))||(n[n.length-1]&128)==0){
                reportTape(7);return;
            }
            for(int i=0;i<n.length-1;i++)if((n[i]&128)!=0){reportTape(7);return;}
            clearEar();clearKeysOnOwner();clearProfile();
            if(machine.loadReady()){
                machine.startTape(d,n,speed==0);reportTape(-1);
            }else if(automatic){
                // Wait for the current ROM's actual empty K editor. No power-cycle,
                // epoch change, RAM write, or synthetic CPU transition.
                cueData=d;cueName=n;prep=10;prepAt=machine.time();
                prepDeadline=prepAt+5*NativeMachine.GRID_HZ;reportTape(5);
            }else{reportTape(7);return;}
            restartPacing();
        });
    }
    public void stopTape(){
        command(()->{
            if(workshopEntry!=null||recordBusy())return;
            clearEar();boolean preparing=prep>=0;
            prep=-1;cueData=cueName=null;tapeHold=false;
            clearKeysOnOwner();machine.stopTape();machine.pause(!canAdvance());
            reportTape(preparing?3:-1);restartPacing();
        });
    }
    public void holdTape(boolean hold){
        command(()->{
            if(workshopEntry!=null||prep<0&&!machine.tapeActive())return;
            if(profileBegin!=0&&hold)profileInterrupted=true;
            clearEar();tapeHold=hold;machine.pause(!canAdvance());
            reportTape(hold?6:prep>=0?5:-1);restartPacing();
        });
    }
    private void prepEvent(){
        if(prep==10){
            if(machine.loadReady()){
                prep=-1;machine.startTape(cueData,cueName,speed==0);
                cueData=cueName=null;reportTape(-1);return;
            }
            if(machine.commandReady()){
                // BC01.2C: allow ten released-key scans after the ROM's
                // observed editor boundary before asserting the first chord.
                prep=0;prepAt=machine.time()+10*SCAN;return;
            }
            else if(machine.time()>=prepDeadline){
                prep=-1;cueData=cueName=null;reportTape(7);return;
            }else{
                prepAt=Math.min(prepDeadline,machine.time()+1024);return;
            }
        }
        if(prep<8){
            long mask=(prep%2==0)?LOAD_KEYS[prep/2]:0;
            for(int i=0;i<40;i++)machine.key(i/5,i%5,(mask&(1L<<i))!=0);
            prepAt+=(prep%2==0?9:10)*SCAN;++prep;
        }else if(prep==8){prepAt+=35*SCAN;++prep;}
        else{
            prep=-1;
            if(machine.loadReady()){machine.startTape(cueData,cueName,speed==0);reportTape(-1);}
            else reportTape(7);
            cueData=cueName=null;
        }
    }
    public void reset() {
        command(() -> {
            if(workshopEntry!=null)endWorkshop("CANCELLED");
            clearKeysOnOwner();
            prep=-1;cueData=cueName=null;tapeHold=false;
            clearEar();clearProfile();machine.coldReset();recState=0;recHold=false;
            machine.pause(!canAdvance());
            resetPerformance();
            sequence = 0; signal = false; ++epoch; clearRecord();publish("-");reportTape(-1);
            cancelTick();
            if (canAdvance()) { deadline = System.nanoTime(); schedule(0); }
        });
    }
    private void schedule(long delay) {
        if (!closing.get() && canAdvance() && !failed)
            pending = executor.schedule(this::tick, Math.max(0,delay),TimeUnit.NANOSECONDS);
    }
    private void tick() {
        pending = null;
        if (closing.get() || !canAdvance() || failed) return;
        try {
            if(workshopEntry!=null){if(perfStart!=0)resetPerformance();workshopTick();return;}
            if(prep>=0 && machine.time()==prepAt)prepEvent();
            long grids=NativeMachine.MAX_BATCH_GRIDS;
            if(prep>=0)grids=Math.min(grids,prepAt-machine.time());
            boolean playing=machine.tapeActive();
            long advanceBegin=playing?System.nanoTime():0;
            if(playing&&profileBegin==0){profileBegin=advanceBegin;profileSpeed=speed;}
            long audioBegin=playing&&speed==1?machine.time():-1;
            boolean recording=recState==2;
            boolean measure=prep<0&&!playing&&!recordBusy();
            long perfBegin=measure?System.nanoTime():0;
            long cpuBegin=measure?ownerCpuClock.getAsLong():-1L;
            long advanced=machine.advance(grids);
            long cpuEnd=measure?ownerCpuClock.getAsLong():-1L;
            long perfAfterAdvance=measure?System.nanoTime():0;
            long cpu=cpuBegin>=0&&cpuEnd>=cpuBegin?cpuEnd-cpuBegin:-1L;
            long[] stage=measure?machine.advanceProfile():null;
            long[] rec=machine.recordStatus();
            if(rec[0]!=recState||recState==2||recState==6){
                if(recording&&recRate==1&&rec[0]==2){
                    try{publishMic(machine.micAudio());}catch(RuntimeException e){clearMic();}
                }
                reportRecord(rec);
            }
            if(advanced!=grids&&recState!=1)throw new IllegalStateException("unexpected native partial advance");
            if(audioBegin>=0){
                if(machine.tapeActive()){try{publishEar(machine.earAudio(audioBegin));}catch(RuntimeException e){clearEar();}}
                else clearEar();
            }
            long statusBegin=playing?System.nanoTime():0;
            if(playing){profileAdvance+=statusBegin-advanceBegin;++profileBatches;}
            if(prep>=0||playing)reportTape(prep>=0?5:-1);
            long pictureBegin=playing?System.nanoTime():0;
            if(playing)profileStatus+=pictureBegin-statusBegin;
            long perfPictureBegin=measure?System.nanoTime():0;
            byte[] picture = machine.picture(sequence);
            if (picture != null) {
                if (picture.length == 0) {
                    if (signal) { signal = false; publish("-"); }
                } else {
                    sequence = ByteBuffer.wrap(picture).order(ByteOrder.LITTLE_ENDIAN).getLong();
                    signal = true;
                    publish(Base64.getEncoder().encodeToString(picture));
                    if(playing)++profileFrames;
                }
            }
            if(measure){long end=System.nanoTime();samplePerformance(perfBegin,end,advanced,perfAfterAdvance-perfBegin,end-perfPictureBegin,picture!=null&&picture.length>0,cpu,stage);}
            else if(perfStart!=0)resetPerformance();
            if(playing){profilePicture+=System.nanoTime()-pictureBegin;if(!machine.tapeActive()&&machine.tapeStatus()[0]==2)finishProfile();}
            // Host pacing only. Never skip machine grids; discard excessive host backlog.
            int rate=(recState==2||recState==6)?recRate:(prep>=0||machine.tapeActive())?speed:1;
            long interval=advanced*PERIOD/NativeMachine.MAX_BATCH_GRIDS;
            if(rate==0){deadline=System.nanoTime();schedule(0);return;}
            deadline += interval/rate;
            long now = System.nanoTime();
            if (now - deadline > 5 * PERIOD || (playing&&!machine.tapeActive()) || (recording&&recState!=2)) deadline = now;
            schedule(deadline - now);
        } catch (Throwable e) { fault(e); }
    }
    @Override public void close() {
        if (!closing.compareAndSet(false,true)) return;
        executor.execute(() -> {
            clearEar();clearMic();recordFile="";running = false; cancelTick();
            if (machine != null) { machine.close(); machine = null; }
            ++epoch; publish("-");
        });
        executor.shutdown();
        try {
            if (!executor.awaitTermination(2, TimeUnit.SECONDS))
                System.err.println("ZX81 owner shutdown still pending; second session prohibited");
        } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
    }
}
