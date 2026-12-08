package com.zx81fold.emulator;

import android.app.Activity;
import android.content.ClipboardManager;
import android.content.ClipData;
import android.content.SharedPreferences;
import android.util.Log;
import android.view.ViewGroup;
import android.webkit.RenderProcessGoneDetail;
import android.widget.LinearLayout;
import android.widget.Button;
import android.widget.TextView;
import android.widget.ScrollView;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Color;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.Base64;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.webkit.JavascriptInterface;
import android.webkit.JsPromptResult;
import android.webkit.JsResult;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.EditText;
import android.widget.Toast;
import java.io.OutputStream;

/**
 * ZX81 Fold first Android alpha.
 * Keeps one native ZX81 owner and existing HMI in a WebView. Geometry changes
 * never recreate the native machine. This video-only gate leaves inputs inactive.
 * All program loading/saving stays local through the Android document picker.
 */
public final class MainActivity extends Activity {
    private static final int PICK_ROM_PROGRAM = 101;
    private static final int SAVE_PROGRAM = 102;
    private static final String HOME = "file:///android_asset/native-index.html";
    private volatile NativeVideoWorker videoWorker;
    private boolean foreground;
    private WebView web;
    private ValueCallback<Uri[]> fileCallback;
    private byte[] pendingSave;
    private String pendingName;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        installCrashReporter();
        SharedPreferences previous = getSharedPreferences("zx81_crash", MODE_PRIVATE);
        String oldCrash = previous.getString("last_crash", null);
        if (oldCrash != null && !oldCrash.isEmpty()) {
            previous.edit().remove("last_crash").apply();
            showDiagnostic("Previous crash report", oldCrash);
            return;
        }
        startEmulator();
    }

    private void startEmulator() {
        try {
            stopVideo();
            initialiseWebView();
        } catch (Throwable failure) {
            Log.e("ZX81Fold", "App failed to start", failure);
            showDiagnostic("Android startup error", Log.getStackTraceString(failure));
        }
    }

    private void initialiseWebView() {
        getWindow().setStatusBarColor(Color.BLACK);
        getWindow().setNavigationBarColor(Color.BLACK);
        getWindow().setSoftInputMode(android.view.WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
        // Do not request WindowInsetsController here: on Android 17 the
        // DecorView does not exist until we have installed our content view.
        web = new WebView(this);
        web.setBackgroundColor(Color.BLACK);
        web.setOverScrollMode(View.OVER_SCROLL_NEVER);
        web.setVerticalScrollBarEnabled(false);
        web.setHorizontalScrollBarEnabled(false);
        setContentView(web);
        // Schedule immersive mode once the WebView is attached to the window.
        // On first startup this avoids PhoneWindow.getInsetsController() NPE.
        web.post(this::applyImmersive);
        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);
        s.setAllowFileAccess(true);
        s.setAllowContentAccess(true);
        s.setAllowFileAccessFromFileURLs(false);
        s.setAllowUniversalAccessFromFileURLs(false);
        s.setSupportZoom(false);
        s.setBuiltInZoomControls(false);
        s.setDisplayZoomControls(false);
        s.setDefaultTextEncodingName("UTF-8");
        s.setMediaPlaybackRequiresUserGesture(true);

        // The only JS-exposed operation is to open the Android system Save As dialog.
        // Keep navigation locked to local bundled assets; don't enable INTERNET.
        web.addJavascriptInterface(new LocalSaveBridge(), "ZX81Android");
        web.addJavascriptInterface(new VideoBridge(), "ZX81Video");
        web.setWebViewClient(new WebViewClient() {
            @Override public boolean onRenderProcessGone(WebView view, RenderProcessGoneDetail detail) {
                String report = "Android WebView renderer stopped. Did it crash? " + detail.didCrash()
                    + "\nRenderer priority: " + detail.rendererPriorityAtExit()
                    + "\nSystem: Android " + Build.VERSION.RELEASE
                    + " (API " + Build.VERSION.SDK_INT + ")";
                Log.e("ZX81Fold", report);
                ViewGroup parent = (ViewGroup) view.getParent();
                if (parent != null) parent.removeView(view);
                if (web == view) { stopVideo(); web = null; }
                view.destroy();
                showDiagnostic("WebView renderer stopped", report);
                return true;
            }
            @Override public void onPageFinished(WebView view,String url) {
                if (web != view || !HOME.equals(url)) return;
                view.evaluateJavascript("document.documentElement.classList.add('native-apk');", null);
                // About is populated from the installed package, not a hard-coded HMI label.
                try {
                    android.content.pm.PackageInfo info = getPackageManager().getPackageInfo(getPackageName(), 0);
                    long code = Build.VERSION.SDK_INT >= 28 ? info.getLongVersionCode() : info.versionCode;
                    String label = "Version " + info.versionName + " (build " + code + ")";
                    view.evaluateJavascript("document.getElementById('aboutVersion').textContent=" + org.json.JSONObject.quote(label), null);
                } catch (android.content.pm.PackageManager.NameNotFoundException ignored) {
                    // Keep the explicit unavailable message rather than report an invented version.
                }
                if (videoWorker == null) {
                    try {
                        videoWorker = new NativeVideoWorker(readStockRom(),android.os.Debug::threadCpuTimeNanos);
                        videoWorker.setRunning(foreground);
                        applyKeepScreenAwake();
                    } catch (Throwable e) {
                        Log.e("ZX81Fold", "Native video startup failed", e);
                        stopVideo();
                        web = null;
                        view.destroy();
                        showDiagnostic("Native video startup error", Log.getStackTraceString(e));
                    }
                }
            }
            @Override public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                return !HOME.equals(request.getUrl().toString());
            }
            @Override public boolean shouldOverrideUrlLoading(WebView view,String url) {
                return !HOME.equals(url);
            }
        });
        web.setWebChromeClient(new WebChromeClient() {
            @Override public boolean onShowFileChooser(WebView view,
                       ValueCallback<Uri[]> callback,FileChooserParams params) {
                if(fileCallback!=null){fileCallback.onReceiveValue(null);}
                fileCallback=callback;
                Intent pick=new Intent(Intent.ACTION_OPEN_DOCUMENT);
                pick.setType("*/*");
                pick.addCategory(Intent.CATEGORY_OPENABLE);
                try {
                    startActivityForResult(pick,PICK_ROM_PROGRAM);
                } catch(ActivityNotFoundException ex){
                    fileCallback.onReceiveValue(null);
                    fileCallback=null;
                    Toast.makeText(MainActivity.this,"No file picker found",Toast.LENGTH_LONG).show();
                }
                return true;
            }
            @Override public boolean onJsAlert(WebView view,String url,String message,JsResult result){
                new AlertDialog.Builder(MainActivity.this).setTitle("ZX81 Fold")
                    .setMessage(message).setPositiveButton("OK",(d,w)->result.confirm())
                    .setOnCancelListener(d->result.cancel()).show();
                return true;
            }
            @Override public boolean onJsConfirm(WebView view,String url,String message,JsResult result){
                new AlertDialog.Builder(MainActivity.this).setTitle("ZX81 Fold")
                    .setMessage(message).setPositiveButton("Yes",(d,w)->result.confirm())
                    .setNegativeButton("No",(d,w)->result.cancel())
                    .setOnCancelListener(d->result.cancel()).show();
                return true;
            }
            @Override public boolean onJsPrompt(WebView view,String url,String message,
                        String defaultValue,JsPromptResult result){
                EditText input=new EditText(MainActivity.this);
                input.setSingleLine(true);
                input.setText(defaultValue==null?"":defaultValue);
                input.setSelectAllOnFocus(true);
                new AlertDialog.Builder(MainActivity.this).setTitle(message)
                    .setView(input).setPositiveButton("OK",(d,w)->result.confirm(input.getText().toString()))
                    .setNegativeButton("Cancel",(d,w)->result.cancel())
                    .setOnCancelListener(d->result.cancel()).show();
                return true;
            }
        });
        web.loadUrl(HOME);
    }

    // The frozen bundled page is read as data only to recover its stock ROM.
    // It is never navigated to or executed by this native integration candidate.
    private byte[] readStockRom() throws Exception {
        java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
        try (java.io.InputStream in = getAssets().open("index.html")) {
            byte[] b = new byte[8192];
            for (int n; (n = in.read(b)) != -1;) {
                out.write(b,0,n);
                if (out.size() > 8 * 1024 * 1024) throw new IllegalStateException("ROM source bound");
            }
        }
        String source = out.toString("UTF-8");
        java.util.regex.Matcher match = java.util.regex.Pattern
            .compile("const ROM_B64 = '([^']+)'").matcher(source);
        if (!match.find()) throw new IllegalStateException("Stock ROM not found");
        byte[] rom = Base64.decode(match.group(1),Base64.DEFAULT);
        if (rom.length != 8192) throw new IllegalStateException("Stock ROM size");
        return rom; // NativeMachine.open verifies the exact digest.
    }
    private final class VideoBridge {
        @JavascriptInterface public String poll(String lastVersion) {
            NativeVideoWorker worker = videoWorker;
            return worker == null ? "0:0:-" : worker.poll(lastVersion);
        }
        @JavascriptInterface public void keys(int source, String mask, String epoch) {
            NativeVideoWorker worker = videoWorker;
            if (worker == null || mask == null || epoch == null || mask.length()>13 || epoch.length()>19) return;
            try { worker.keys(source,Long.parseLong(mask),Long.parseLong(epoch)); }
            catch (NumberFormatException ignored) { }
        }
        @JavascriptInterface public void programmingPause(boolean paused) {
            NativeVideoWorker worker = videoWorker;
            if (worker != null) worker.setProgrammingPaused(paused);
        }
        @JavascriptInterface public String earAudio(String request) {
            NativeVideoWorker w=videoWorker;
            if(w==null||request==null||request.length()>19)return "";
            try{return w.earAudio(Long.parseLong(request));}
            catch(NumberFormatException e){return "";}
        }
        @JavascriptInterface public String recordStatus() {
            NativeVideoWorker w=videoWorker;
            return w==null?"0:0:0:1:0:0:0:0::0":w.recordStatus();
        }
        @JavascriptInterface public String recordedFile() {
            NativeVideoWorker w=videoWorker;return w==null?"":w.recordedFile();
        }
        @JavascriptInterface public String micAudio(String request) {
            NativeVideoWorker w=videoWorker;
            if(w==null||request==null||request.length()>19)return "";
            try{return w.micAudio(Long.parseLong(request));}
            catch(NumberFormatException e){return "";}
        }
        @JavascriptInterface public void recordStart(String epoch,String request) {
            NativeVideoWorker w=videoWorker;
            if(w==null||epoch==null||request==null||epoch.length()>19||request.length()>19)return;
            try{w.recordStart(Long.parseLong(epoch),Long.parseLong(request));}catch(NumberFormatException ignored){}
        }
        @JavascriptInterface public void recordCancel(String epoch,String request) {
            NativeVideoWorker w=videoWorker;
            if(w==null||epoch==null||request==null||epoch.length()>19||request.length()>19)return;
            try{w.recordCancel(Long.parseLong(epoch),Long.parseLong(request));}catch(NumberFormatException ignored){}
        }
        @JavascriptInterface public void recordHold(boolean hold,String epoch,String request) {
            NativeVideoWorker w=videoWorker;
            if(w==null||epoch==null||request==null||epoch.length()>19||request.length()>19)return;
            try{w.recordHold(hold,Long.parseLong(epoch),Long.parseLong(request));}catch(NumberFormatException ignored){}
        }
        @JavascriptInterface public void workshopRead(String epoch,String request) {
            NativeVideoWorker w=videoWorker;
            if(w==null||epoch==null||request==null||epoch.length()>19||request.length()>19)return;
            try{w.workshopRead(Long.parseLong(epoch),Long.parseLong(request));}catch(NumberFormatException ignored){}
        }
        @JavascriptInterface public void workshopFastReplace(String epoch,String request,String plan) {workshopSubmit(epoch,request,plan,false);}
        @JavascriptInterface public void workshopExport(String epoch,String request,String plan) {workshopSubmit(epoch,request,plan,true);}
        @JavascriptInterface public String workshopExportResult() {
            NativeVideoWorker w=videoWorker;return w==null?"":w.workshopExportResult();
        }
        // Production Workshop accepts compact image plans only. The old
        // automated keyboard-entry oracle is not exposed to the WebView.
        private void workshopSubmit(String epoch,String request,String plan,boolean export) {
            NativeVideoWorker w=videoWorker;
            if(w==null||epoch==null||request==null||plan==null||epoch.length()>19||request.length()>19||plan.length()>180000)return;
            try{
                String[] rows=plan.split("\\n",-1);
                if(rows.length<1||rows.length>WorkshopEntry.MAX_COMPACT_LINES)return;
                int[] numbers=new int[rows.length];long[][] keys=new long[rows.length][];byte[][] expected=new byte[rows.length][];
                for(int i=0;i<rows.length;i++){
                    String[] f=rows[i].split("\\t",-1);
                    if(f.length!=3||!f[2].isEmpty()||f[1].length()<2||f[1].length()>1000||(f[1].length()&1)!=0)return;
                    numbers[i]=Integer.parseInt(f[0]);expected[i]=new byte[f[1].length()/2];
                    for(int j=0;j<expected[i].length;j++)expected[i][j]=(byte)Integer.parseInt(f[1].substring(2*j,2*j+2),16);
                    keys[i]=new long[0];
                }
                if(export)w.workshopExport(Long.parseLong(epoch),Long.parseLong(request),numbers,keys,expected);
                else w.workshopReplace(Long.parseLong(epoch),Long.parseLong(request),numbers,keys,expected,true);
            }catch(IllegalArgumentException ignored){}
        }
        @JavascriptInterface public void workshopCancel(String epoch,String request) {
            NativeVideoWorker w=videoWorker;
            if(w==null||epoch==null||request==null||epoch.length()>19||request.length()>19)return;
            try{w.workshopCancel(Long.parseLong(epoch),Long.parseLong(request));}catch(NumberFormatException ignored){}
        }
        @JavascriptInterface public String workshopWriteResult() {
            NativeVideoWorker w=videoWorker;return w==null?"":w.workshopWriteResult();
        }
        @JavascriptInterface public String workshopResult() {
            NativeVideoWorker w=videoWorker;return w==null?"":w.workshopResult();
        }
        @JavascriptInterface public String tapeStatus() {
            NativeVideoWorker w=videoWorker;
            return w==null?"0:0:0:0:0:0:1:0:0:0":w.tapeStatus();
        }
        @JavascriptInterface public void playTape(String data,String name,boolean automatic,String epoch,String request) {
            NativeVideoWorker w=videoWorker;
            if(w==null||data==null||name==null||epoch==null||request==null||request.length()>19||data.length()>21840||name.length()>172||epoch.length()>19)return;
            try { w.playTape(Base64.decode(data,Base64.DEFAULT),Base64.decode(name,Base64.DEFAULT),automatic,Long.parseLong(epoch),Long.parseLong(request)); }
            catch(IllegalArgumentException ignored) { }
        }
        @JavascriptInterface public void tapeSpeed(int speed) {
            NativeVideoWorker w=videoWorker;if(w!=null)w.tapeSpeed(speed);
        }
        @JavascriptInterface public void stopTape() {
            NativeVideoWorker w=videoWorker;if(w!=null)w.stopTape();
        }
        @JavascriptInterface public void holdTape(boolean hold) {
            NativeVideoWorker w=videoWorker;if(w!=null)w.holdTape(hold);
        }
        @JavascriptInterface public void reset() {
            NativeVideoWorker worker = videoWorker;
            if (worker != null) worker.reset();
        }
    }
    // The window flag is independent of the emulated clock and never acquires a wake lock.
    private boolean keepScreenAwake() {
        return getSharedPreferences("zx81_display", MODE_PRIVATE).getBoolean("keep_screen_awake", true);
    }
    private void applyKeepScreenAwake() {
        int flag = android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON;
        if (foreground && videoWorker != null && keepScreenAwake()) getWindow().addFlags(flag);
        else getWindow().clearFlags(flag);
    }
    private void stopVideo() {
        NativeVideoWorker worker = videoWorker;
        videoWorker = null;
        applyKeepScreenAwake();
        if (worker != null) worker.close();
    }
    @Override protected void onResume() {
        super.onResume();
        foreground = true;
        if (videoWorker != null) videoWorker.setRunning(true);
        applyKeepScreenAwake();
    }
    @Override protected void onPause() {
        foreground = false;
        if (videoWorker != null) videoWorker.setRunning(false);
        applyKeepScreenAwake();
        super.onPause();
    }

    // Diagnostic alpha: preserve the Android stack trace when the Java process fails.
    // On the next launch the report appears before the ZX81 WebView is created.
    private void installCrashReporter() {
        final Thread.UncaughtExceptionHandler previous = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, failure) -> {
            try {
                getSharedPreferences("zx81_crash", MODE_PRIVATE).edit()
                    .putString("last_crash", "Thread: " + thread.getName() + "\n"
                        + Log.getStackTraceString(failure))
                    .commit();
            } catch (Throwable ignored) { }
            if (previous != null) previous.uncaughtException(thread, failure);
            else android.os.Process.killProcess(android.os.Process.myPid());
        });
    }

    private void showDiagnostic(String heading, String report) {
        // Avoid WebView for reporting a WebView failure.
        LinearLayout page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setPadding(22, 24, 22, 24);
        page.setBackgroundColor(Color.rgb(25, 25, 25));
        TextView title = new TextView(this);
        title.setText("ZX81 FOLD - DIAGNOSTICS\n" + heading);
        title.setTextSize(20);
        title.setTextColor(Color.WHITE);
        title.setPadding(0, 0, 0, 20);
        page.addView(title);
        TextView details = new TextView(this);
        details.setText("Android " + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT
            + ")\n\n" + report);
        details.setTextColor(Color.WHITE);
        details.setTextSize(12);
        details.setTextIsSelectable(true);
        ScrollView scroller = new ScrollView(this);
        scroller.addView(details);
        page.addView(scroller, new LinearLayout.LayoutParams(-1, 0, 1f));
        Button copy = new Button(this);
        copy.setText("COPY ERROR REPORT");
        copy.setOnClickListener(v -> {
            ClipboardManager clipboard = (ClipboardManager) getSystemService(CLIPBOARD_SERVICE);
            clipboard.setPrimaryClip(ClipData.newPlainText("ZX81 Fold error", details.getText()));
            toast("Error copied. Paste it into our ChatGPT conversation.");
        });
        page.addView(copy);
        Button retry = new Button(this);
        retry.setText("TRY TO OPEN ZX81");
        retry.setOnClickListener(v -> startEmulator());
        page.addView(retry);
        setContentView(page);
    }

    private void applyImmersive(){
        // Window.getInsetsController() can throw an NPE before a DecorView
        // exists (observed on Samsung Android 17 / API 37). Work from the
        // attached decor view instead and safely skip until it is available.
        View decor = getWindow().peekDecorView();
        if (decor == null || !decor.isAttachedToWindow()) return;
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController controller = decor.getWindowInsetsController();
            if (controller != null) {
                controller.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                controller.setSystemBarsBehavior(
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            decor.setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION |
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN |
                View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }
    }

    // Fold and rotation are configuration changes, not an emulator reboot.
    @Override public void onConfigurationChanged(Configuration newConfig){
        super.onConfigurationChanged(newConfig);
        applyImmersive();
        if(web!=null){
            web.requestLayout();
            web.evaluateJavascript("window.dispatchEvent(new Event('resize'));",null);
        }
    }
    @Override public void onWindowFocusChanged(boolean hasFocus){
        super.onWindowFocusChanged(hasFocus);
        if(hasFocus)applyImmersive();
    }

    // A content:// URI from ACTION_OPEN_DOCUMENT goes to <input type=file>.
    @Override protected void onActivityResult(int requestCode,int resultCode,Intent data){
        super.onActivityResult(requestCode,resultCode,data);
        if(requestCode==PICK_ROM_PROGRAM){
            if(fileCallback!=null){
                Uri uri=resultCode==RESULT_OK&&data!=null?data.getData():null;
                fileCallback.onReceiveValue(uri!=null?new Uri[]{uri}:null);
                fileCallback=null;
            }
        } else if(requestCode==SAVE_PROGRAM){
            byte[] save=pendingSave;pendingSave=null;pendingName=null;
            if(resultCode==RESULT_OK&&data!=null&&data.getData()!=null&&save!=null){
                try(OutputStream out=getContentResolver().openOutputStream(data.getData())){
                    if(out==null)throw new Exception("Cannot open destination");
                    out.write(save);
                    toast("Cassette saved");
                } catch(Exception ex){toast("Save failed: "+ex.getMessage());}
            }
        }
        applyImmersive();
    }
    private void toast(String s){Toast.makeText(this,s,Toast.LENGTH_LONG).show();}
    private final class LocalSaveBridge {
        @JavascriptInterface public boolean getKeepScreenAwake(){
            return keepScreenAwake();
        }
        @JavascriptInterface public void setKeepScreenAwake(boolean enabled){
            runOnUiThread(()->{
                getSharedPreferences("zx81_display", MODE_PRIVATE).edit().putBoolean("keep_screen_awake",enabled).apply();
                applyKeepScreenAwake();
            });
        }
        // Called only by a direct tap on BASIC Workshop PASTE/COPY.
        // The local WebView cannot always use navigator.clipboard on file://.
        @JavascriptInterface public String readClipboard(){
            try {
                ClipboardManager board=(ClipboardManager)getSystemService(CLIPBOARD_SERVICE);
                if(board==null||!board.hasPrimaryClip())return "";
                ClipData data=board.getPrimaryClip();
                if(data==null||data.getItemCount()==0)return "";
                CharSequence value=data.getItemAt(0).coerceToText(MainActivity.this);
                if(value==null)return "";
                String text=value.toString();
                return text.length()>30000?text.substring(0,30000):text;
            } catch(Exception ignored){return "";}
        }
        @JavascriptInterface public void writeClipboard(String text){
            if(text==null||text.length()>30000)return;
            runOnUiThread(()->{
                ClipboardManager board=(ClipboardManager)getSystemService(CLIPBOARD_SERVICE);
                if(board!=null)board.setPrimaryClip(ClipData.newPlainText("ZX81 BASIC",text));
            });
        }
        @JavascriptInterface public void saveFile(String filename,String encoded){
            // The bridge is called on a WebView thread, not the Android UI thread.
            if(encoded==null || encoded.length()>2000000)return;
            try{
                byte[] data=Base64.decode(encoded,Base64.DEFAULT);
                runOnUiThread(()->startSavePicker(filename,data));
            }catch(IllegalArgumentException ex){runOnUiThread(()->toast("Tape data invalid"));}
        }
    }
    private void startSavePicker(String requested,byte[] data){
        if(pendingSave!=null){toast("Finish the previous recording first");return;}
        pendingSave=data;
        String safe=(requested==null?"zx81_program.p":requested)
            .replaceAll("[^a-zA-Z0-9 _().-]","_");
        // Diagnostic build: permit a self-contained JSON report without
        // changing the historical cassette .P export contract.
        boolean json=safe.toLowerCase(java.util.Locale.ROOT).endsWith(".json");
        if(!json && !safe.toLowerCase(java.util.Locale.ROOT).endsWith(".p"))safe+=".p";
        pendingName=safe;
        Intent intent=new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.setType(json?"application/json":"application/octet-stream");
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.putExtra(Intent.EXTRA_TITLE,safe);
        try{startActivityForResult(intent,SAVE_PROGRAM);}
        catch(ActivityNotFoundException ex){pendingSave=null;pendingName=null;toast("No Save As file picker found");}
    }

    @Override public void onBackPressed(){
        // Close the recorder/help first; otherwise explicitly warn before
        // ending a session, since a real ZX81 loses unsaved RAM on power off.
        if(web!=null){
            web.evaluateJavascript("(function(){var g=document.getElementById('workshopGfxShade');"+
                "if(g&&g.classList.contains('show')){document.getElementById('workshopGfxClose').click();return 'closed';}"+
                "var w=document.getElementById('workshopOverlay');"+
                "if(w&&w.classList.contains('show')){document.getElementById('workshopClose').click();return 'closed';}"+
                "var t=document.getElementById('tapeOverlay');"+
                "if(t&&t.classList.contains('show')){document.getElementById('tapeClose').click();return 'closed';}"+
                "var n=document.getElementById('dialog');"+
                "if(n&&n.classList.contains('open')){document.getElementById('close').click();return 'closed';}"+
                "return 'exit';})()", value->{
                    if(value!=null&&value.contains("closed"))return;
                    new AlertDialog.Builder(this).setTitle("Switch off ZX81?")
                        .setMessage("Unsaved programs and variables will be lost.")
                        .setPositiveButton("Power off",(d,w)->finish())
                        .setNegativeButton("Keep running",(d,w)->{}).show();
                });
            return;
        }
        super.onBackPressed();
    }
    @Override protected void onDestroy(){
        stopVideo();
        if(web!=null){
            web.removeJavascriptInterface("ZX81Video");
            web.removeJavascriptInterface("ZX81Android");
            web.destroy();
            web=null;
        }
        super.onDestroy();
    }
}