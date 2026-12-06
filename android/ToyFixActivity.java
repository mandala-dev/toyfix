package dev.mandala.toyfix;

import android.content.res.AssetManager;
import org.libsdl.app.SDLActivity;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

public class ToyFixActivity extends SDLActivity {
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
        return new String[] {new File(root, "examples/startup-chair.toyfix").getAbsolutePath()};
    }
}
