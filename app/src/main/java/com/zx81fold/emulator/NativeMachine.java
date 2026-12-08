package com.zx81fold.emulator;

import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

/**
 * F03.7A: one process-wide native ZX81 session, confined to its owner worker.
 * Not a JavaScript interface. HMI commands must be queued on that worker.
 * Geometry and WebView repaint never create, reset or advance this object.
 */
public final class NativeMachine implements AutoCloseable {
    public static final long GRID_HZ = 13000000L;
    public static final long MAX_BATCH_GRIDS = GRID_HZ / 50;
    private static final String ROM_SHA256 = "14ad84f4243efcd41587ff46ab932d11087043e8d455a1ed2a227b9657828dfa";
    private static boolean claimed;
    static { System.loadLibrary("zx81machine"); }

    private final Thread owner;
    private final byte[] workshopRom;
    private long handle;

    private NativeMachine(byte[] rom) {
        owner = Thread.currentThread();workshopRom=rom.clone();
        handle = createNative(rom);
        if (handle == 0) throw new IllegalStateException("native session creation failed");
    }
    public static synchronized NativeMachine open(byte[] rom) {
        if (claimed) throw new IllegalStateException("native machine already owned");
        if (rom == null || rom.length != 8192) throw new IllegalArgumentException("invalid ROM size");
        byte[] image = rom.clone();
        try {
            byte[] digest = MessageDigest.getInstance("SHA-256").digest(image);
            StringBuilder hex = new StringBuilder(64);
            for (byte b : digest) {
                hex.append(Character.forDigit((b >>> 4) & 15, 16));
                hex.append(Character.forDigit(b & 15, 16));
            }
            if (!ROM_SHA256.contentEquals(hex)) throw new IllegalArgumentException("unqualified ROM");
        } catch (NoSuchAlgorithmException e) {
            throw new IllegalStateException("SHA-256 unavailable", e);
        }
        NativeMachine machine = new NativeMachine(image);
        claimed = true;
        return machine;
    }
    private long checkedHandle() {
        if (Thread.currentThread() != owner) throw new IllegalStateException("wrong native owner thread");
        if (handle == 0) throw new IllegalStateException("closed native machine");
        return handle;
    }
    public long time() { return timeNative(checkedHandle()); }
    public long advance(long grids) {
        if (grids < 0 || grids > MAX_BATCH_GRIDS) throw new IllegalArgumentException("invalid batch");
        return advanceNative(checkedHandle(), grids);
    }
    public long[] advanceProfile(){return advanceProfileNative(checkedHandle());}
    private static native long[] advanceProfileNative(long handle);
    // Owner worker only. Empty packet = signal unavailable; null = unchanged.
    // Consumer must reset its sequence to zero on coldReset or a new session.
    public byte[] picture(long after) {
        if (after < 0) throw new IllegalArgumentException("negative picture sequence");
        return pictureNative(checkedHandle(), after);
    }
    public void coldReset() { coldResetNative(checkedHandle()); }
    public void pause(boolean paused) { pauseNative(checkedHandle(), paused); }
    public void key(int row, int col, boolean down) { keyNative(checkedHandle(), row, col, down); }
    public void clearKeys() { clearKeysNative(checkedHandle()); }
    public void startTape(byte[] data, byte[] zx81Name) { startTape(data,zx81Name,false); }
    public void startTape(byte[] data, byte[] zx81Name, boolean turbo) { startTapeNative(checkedHandle(), data, zx81Name,turbo); }
    byte[] workshopDecimal(String text){checkedHandle();return workshopDecimalNative(workshopRom,text);}
    void startWorkshopTape(byte[] data){startWorkshopTapeNative(checkedHandle(),data);}
    private static native byte[] workshopDecimalNative(byte[] rom,String text);
    private static native void startWorkshopTapeNative(long handle,byte[] data);
    public void stopTape() { stopTapeNative(checkedHandle()); }
    public long tapeEnd() { return tapeEndNative(checkedHandle()); }
    public boolean loadReady() { return loadReadyNative(checkedHandle()); }
    public boolean commandReady() { return commandReadyNative(checkedHandle()); }
    private static native boolean commandReadyNative(long handle);
    public long[] tapeStatus() { return tapeStatusNative(checkedHandle()); }
    public byte[] earAudio(long begin){return earAudioNative(checkedHandle(),begin);}
    public long[] tapeProfile() { return tapeProfileNative(checkedHandle()); }
    public boolean tapeActive() { return tapeActiveNative(checkedHandle()); }
    public long[] recordStatus(){return recordStatusNative(checkedHandle());}
    public boolean recordStart(boolean normal){return recordStartNative(checkedHandle(),normal);}
    public boolean recordCancel(){return recordCancelNative(checkedHandle());}
    public byte[] recordBytes(boolean name){return recordBytesNative(checkedHandle(),name);}
    public byte[] micAudio(){return micAudioNative(checkedHandle());}
    public byte[] workshopListing(){return workshopListingNative(checkedHandle());}
    private static native byte[] workshopListingNative(long handle);
    private static native long[] recordStatusNative(long handle);
    private static native boolean recordStartNative(long handle,boolean normal);
    private static native boolean recordCancelNative(long handle);
    private static native byte[] recordBytesNative(long handle,boolean name);
    private static native byte[] micAudioNative(long handle);
    @Override public void close() {
        if (Thread.currentThread() != owner) throw new IllegalStateException("wrong native owner thread");
        synchronized (NativeMachine.class) {
            if (handle == 0) return;
            destroyNative(handle);
            handle = 0;
            claimed = false;
        }
    }
    private static native long createNative(byte[] rom);
    private static native void destroyNative(long handle);
    private static native long timeNative(long handle);
    private static native long advanceNative(long handle, long grids);
    private static native byte[] pictureNative(long handle, long after);
    private static native void coldResetNative(long handle);
    private static native void pauseNative(long handle, boolean paused);
    private static native void keyNative(long handle, int row, int col, boolean down);
    private static native void clearKeysNative(long handle);
    private static native void startTapeNative(long handle, byte[] data, byte[] name, boolean turbo);
    private static native void stopTapeNative(long handle);
    private static native long tapeEndNative(long handle);
    private static native boolean loadReadyNative(long handle);
    private static native long[] tapeStatusNative(long handle);
    private static native byte[] earAudioNative(long handle,long begin);
    private static native long[] tapeProfileNative(long handle);
    private static native boolean tapeActiveNative(long handle);
}
