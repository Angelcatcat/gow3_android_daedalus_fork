package ro.cobrabm.fexdroid;

import android.content.Context;
import android.os.Build;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.Date;

public final class Diagnostics {
    private Diagnostics() {}
    public static File directory(Context context) {
        File dir=new File(context.getFilesDir(),"diagnostics/logs");
        dir.mkdirs();
        return dir;
    }
    public static synchronized void record(Context c,String message) {
        try {
            File dir=directory(c), log=new File(dir,"launcher.log");
            if (log.length()>524288) log.renameTo(new File(dir,"launcher.previous.log"));
            try (PrintWriter out=new PrintWriter(new OutputStreamWriter(
                    new FileOutputStream(log,true),StandardCharsets.UTF_8))) {
                out.println(new Date()+"  "+message);
            }
        } catch (Exception ex) { android.util.Log.e("GOW2018","log",ex); }
    }
    public static void start(Context context) {
        Context c=context.getApplicationContext();
        record(c,"GOW 2018 · 0.1.0-r15  Android "+Build.VERSION.SDK_INT+" "+Build.MANUFACTURER+" "+Build.MODEL);
        try {
            File old=new File(c.getFilesDir(),"gow3port/logs/android-game.log");
            File saved=new File(directory(c),"first-build.log");
            if (old.isFile() && !saved.exists()) java.nio.file.Files.copy(old.toPath(),saved.toPath());
            if (Build.VERSION.SDK_INT>=30) {
                android.app.ActivityManager am=c.getSystemService(android.app.ActivityManager.class);
                for (android.app.ApplicationExitInfo info:am.getHistoricalProcessExitReasons(c.getPackageName(),0,3))
                    record(c,"Previous exit "+info.getTimestamp()+" reason="+info.getReason()+" status="+info.getStatus());
            }
        } catch (Exception ex) { record(c,ex.toString()); }
    }
    public static synchronized File nextRun(Context context) {
        File dir=directory(context), now=new File(dir,"android-game.log");
        if (now.isFile()) now.renameTo(new File(dir,"previous-game.log"));
        return now;
    }
}
