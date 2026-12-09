package dev.mandala.toyfix;

import android.content.Context;
import android.content.res.AssetManager;
import android.view.MotionEvent;
import android.view.View;
import org.libsdl.app.SDLSurface;
import org.libsdl.app.SDLActivity;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

public class ToyFixActivity extends SDLActivity {
    private static native void finishTouchSample();

    ProjectDocuments documents;
    static native void documentChosen(int selection,String path);
    @Override protected void onCreate(android.os.Bundle state) {
        documents = new ProjectDocuments(this);
        super.onCreate(state);
    }
    @Override protected void onActivityResult(int request,int result,android.content.Intent data) {
        if (!documents.result(request,result,data)) super.onActivityResult(request,result,data);
    }

    private TabletPairing pairing;
    private String relayUrl;
    public boolean hasPairingRelay() {
        if (relayUrl == null) {
            try (java.io.BufferedReader in = new java.io.BufferedReader(new java.io.InputStreamReader(getAssets().open("pairing-url")))) {
                relayUrl = in.readLine();
            } catch (IOException e) { relayUrl = ""; }
        }
        return relayUrl != null && relayUrl.startsWith("https://");
    }
    public synchronized void startPairing(String mailbox, String token, String code) {
        stopPairing();
        pairing = new TabletPairing(this,relayUrl,mailbox,token,code);
        pairing.start();
    }
    public synchronized void stopPairing() {
        if (pairing != null) pairing.interrupt();
        pairing = null;
    }
    public synchronized void pairingFailed(TabletPairing source) {
        if (source != pairing) return;
        runOnUiThread(new Runnable() { public void run() {
            android.widget.Toast.makeText(ToyFixActivity.this,"Pairing ended. Disconnect and reconnect to try again.",android.widget.Toast.LENGTH_LONG).show();
        }});
    }
    @Override protected SDLSurface createSDLSurface(Context context) {
        return new SDLSurface(context) {
            @Override public boolean onTouch(View view, MotionEvent event) {
                boolean handled = super.onTouch(view, event);
                // SDL queues individual finger events for this MotionEvent.
                if (event.getActionMasked() == MotionEvent.ACTION_MOVE && event.getPointerCount() == 2)
                    finishTouchSample();
                return handled;
            }
        };
    }

    @Override protected String[] getLibraries() {
        return new String[] {"SDL3", "toyfix"};
    }

    // ToyFix resolves scene sidecars and image paths with std::filesystem.
    // Seed ordinary files on first launch so edits survive app restarts.
    private void seed(String asset, File destination) throws IOException {
        AssetManager assets = getAssets();
        String[] children = assets.list(asset);
        if (children != null && children.length > 0) {
            Files.createDirectories(destination.toPath());
            for (String child : children) seed(asset + "/" + child, new File(destination, child));
        } else if (!destination.exists()) {
            File temp = File.createTempFile("seed-", ".tmp", destination.getParentFile());
            try (InputStream input = assets.open(asset)) {
                Files.copy(input, temp.toPath(), StandardCopyOption.REPLACE_EXISTING);
                Files.move(temp.toPath(), destination.toPath(), StandardCopyOption.ATOMIC_MOVE);
            } finally {
                Files.deleteIfExists(temp.toPath());
            }
        }
    }

    @Override protected String[] getArguments() {
        File root = new File(getFilesDir(), "toyfix");
        try {
            seed("toyfix", root);
        } catch (IOException e) {
            throw new IllegalStateException("Could not unpack ToyFix assets", e);
        }
        String scene = new File(root, "examples/startup-chair.toyfix").getAbsolutePath();
        if (getPackageName().equals("dev.mandala.toyfix.devcheck") &&
                getIntent().getBooleanExtra("disable-save-warning", false)) {
            return new String[] {scene, "--disable-save-warning"};
        }
        return new String[] {scene};
    }
}
