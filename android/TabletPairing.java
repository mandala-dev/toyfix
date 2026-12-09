package dev.mandala.toyfix;

import android.content.res.AssetManager;
import org.json.JSONObject;
import java.io.*;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.security.KeyStore;
import java.security.cert.CertificateFactory;
import java.util.UUID;
import javax.net.ssl.*;

// Outbound HTTPS only. The wire protocol has two operations and never accepts
// arbitrary mailbox commands, filenames, or scripts from the server.
final class TabletPairing extends Thread {
    private final AssetManager assets;
    private final String url, token, code;
    private final Path mailbox;
    private SSLSocketFactory tls;
    private final ToyFixActivity activity;

    TabletPairing(ToyFixActivity activity, String url, String dir, String token, String code) {
        this.activity = activity;
        this.assets = activity.getAssets();
        this.url = url;
        this.mailbox = Paths.get(dir);
        this.token = token;
        this.code = code;
    }
    private JSONObject post(String path, JSONObject data) throws Exception {
        HttpsURLConnection c = (HttpsURLConnection)new URL(url + path).openConnection();
        try {
            if (tls != null) c.setSSLSocketFactory(tls);
            c.setInstanceFollowRedirects(false);
            c.setConnectTimeout(5000);
            c.setReadTimeout(10000);
            c.setRequestMethod("POST");
            c.setRequestProperty("Authorization","Bearer " + token);
            c.setRequestProperty("Content-Type","application/json");
            c.setDoOutput(true);
            try (OutputStream out = c.getOutputStream()) { out.write(data.toString().getBytes(StandardCharsets.UTF_8)); }
            try (BufferedReader in = new BufferedReader(new InputStreamReader(c.getInputStream(),StandardCharsets.UTF_8))) {
                return new JSONObject(in.readLine());
            }
        } finally { c.disconnect(); }
    }
    private static String quoted(String value) {
        if (value.length()>256) throw new IllegalArgumentException("Invalid name");
        for (int i=0;i<value.length();++i) if (value.charAt(i)<32) throw new IllegalArgumentException("Invalid name");
        return "\"" + value.replace("\\","\\\\").replace("\"","\\\"") + "\"";
    }
    private JSONObject execute(JSONObject job) throws Exception {
        String op = job.getString("op");
        String argument = token + " " + (System.currentTimeMillis()+4000);
        if (op.equals("rename")) argument += " " + quoted(job.getString("expected")) + " " + quoted(job.getString("name"));
        else if (!op.equals("selection")) throw new IllegalArgumentException("Unknown operation");
        String id = UUID.randomUUID().toString().replace("-","");
        Path tmp=mailbox.resolve(id+".tmp"), request=mailbox.resolve("request-"+id), reply=mailbox.resolve("reply-"+id);
        try {
            Files.write(tmp,("paired_"+op+"\n"+argument+"\n").getBytes(StandardCharsets.UTF_8));
            Files.move(tmp,request,StandardCopyOption.ATOMIC_MOVE);
            for (int i=0;i<100;++i) {
                if (Files.exists(reply)) return new JSONObject(new String(Files.readAllBytes(reply),StandardCharsets.UTF_8));
                Thread.sleep(50);
            }
            throw new IOException("ToyFix did not answer in time");
        } finally { Files.deleteIfExists(tmp); Files.deleteIfExists(request); Files.deleteIfExists(reply); }
    }
    @Override public void run() {
        try {
            try (InputStream ca = assets.open("pairing-ca.pem")) {
                KeyStore roots = KeyStore.getInstance(KeyStore.getDefaultType());
                roots.load(null,null);
                roots.setCertificateEntry("relay",CertificateFactory.getInstance("X.509").generateCertificate(ca));
                TrustManagerFactory trust=TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
                trust.init(roots);
                SSLContext ctx=SSLContext.getInstance("TLS");
                ctx.init(null,trust.getTrustManagers(),null);
                tls=ctx.getSocketFactory();
            } catch (FileNotFoundException useSystemTrust) { }
            post("/device/connect",new JSONObject().put("code",code));
            while (!isInterrupted()) {
                JSONObject job=post("/device/poll",new JSONObject());
                if (job.has("id") && !isInterrupted()) {
                    JSONObject result;
                    try { result=execute(job); }
                    catch (InterruptedException stopped) { break; }
                    catch (Exception e) { result=new JSONObject().put("error","Tablet could not execute this command"); }
                    post("/device/result",result.put("id",job.getString("id")));
                }
            }
        } catch (Exception e) {
            if (!isInterrupted()) activity.pairingFailed(this);
        } finally {
            try { post("/device/disconnect",new JSONObject()); } catch (Exception ignored) { }
        }
    }
}
