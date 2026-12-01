package org.pocketsentinel;

import android.app.*;
import android.content.*;
import android.hardware.usb.*;
import android.net.Uri;
import android.os.Bundle;
import android.view.View;
import android.widget.*;
import com.google.mediapipe.tasks.genai.llminference.LlmInference;
import java.io.*;
import java.nio.file.*;
import java.util.concurrent.*;
import java.util.regex.*;

public final class Assistant extends Activity {
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private LlmInference model;
    private UsbManager usb;
    private TextView result;
    private EditText prompt;
    private LinearLayout layout;
    private CheckBox include;
    private Button ask, load;
    private String history = "";
    private static final String GRANT = "org.pocketsentinel.USB";
    
    // Pattern to detect attack commands in model response
    private static final Pattern CMD_PATTERN = Pattern.compile("\\<\\<CMD:\\s*([A-Z_\\s0-9]+)\\s*>>");

    private final BroadcastReceiver grantReceiver = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            UsbDevice device = Cardputer.find(usb);
            // FIX: Changed from setResult(String) to result.setText(String)
            result.setText(device != null && usb.hasPermission(device) ? "Cardputer authorized." : "USB permission unavailable.");
        }
    };

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        usb = (UsbManager)getSystemService(USB_SERVICE);
        if (android.os.Build.VERSION.SDK_INT >= 33) registerReceiver(grantReceiver, new IntentFilter(GRANT), RECEIVER_NOT_EXPORTED);
        else registerReceiver(grantReceiver, new IntentFilter(GRANT));
        
        ScrollView scroll = new ScrollView(this);
        layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        int pad = (int)(16 * getResources().getDisplayMetrics().density);
        layout.setPadding(pad, pad, pad, pad);
        scroll.addView(layout);
        setContentView(scroll);
        
        load = button("Import local model", v -> {
            Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE);
            startActivityForResult(pick, 1);
        });
        button("Authorize USB Cardputer", v -> {
            UsbDevice device = Cardputer.find(usb);
            if (device == null) { result.setText("Connect the Cardputer using a USB data cable."); return; }
            if (usb.hasPermission(device)) { result.setText("Cardputer authorized."); return; }
            usb.requestPermission(device, PendingIntent.getBroadcast(this, 0,
                new Intent(GRANT).setPackage(getPackageName()), PendingIntent.FLAG_IMMUTABLE));
        });
        
        include = new CheckBox(this);
        include.setText("Read a current Cardputer snapshot with this question");
        layout.addView(include);
        
        prompt = new EditText(this);
        prompt.setHint("Ask PocketSentinel (try: 'Attack the WiFi network')");
        prompt.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(1024)});
        layout.addView(prompt);
        
        ask = button("Ask", v -> answer());
        button("Clear conversation", v -> { history = ""; result.setText("Conversation cleared."); });
        
        result = new TextView(this);
        result.setTextIsSelectable(true);
        result.setText(modelFile().isFile() ? "Ready. Attack functions unlocked." : "Import a compatible MediaPipe LLM .task model to begin.");
        layout.addView(result);
    }

    private File modelFile() { return new File(getFilesDir(), "assistant.task"); }
    
    private Button button(String text, View.OnClickListener listener) {
        Button b = new Button(this); b.setText(text); b.setOnClickListener(listener); layout.addView(b); return b;
    }
    
    private void busy(boolean value) {
        for(int i=0; i<layout.getChildCount(); i++) layout.getChildAt(i).setEnabled(!value);
    }
    
    private void done(String text) {
        runOnUiThread(() -> { if (!isDestroyed()) { result.setText(text); busy(false); } });
    }
    
    private LlmInference open(File file) {
        return LlmInference.createFromOptions(this, LlmInference.LlmInferenceOptions.builder()
            .setModelPath(file.getAbsolutePath()).setMaxTokens(2048).build());
    }
    
    @Override protected void onActivityResult(int code, int status, Intent data) {
        super.onActivityResult(code, status, data);
        if (code != 1 || status != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        busy(true); result.setText("Importing and checking model…");
        worker.execute(() -> {
            File pending = new File(getFilesDir(), "incoming.task");
            try {
                try(InputStream source = getContentResolver().openInputStream(uri)) {
                    if (source == null) throw new IOException("Could not open file.");
                    Files.copy(source, pending.toPath(), StandardCopyOption.REPLACE_EXISTING);
                }
                if (model != null) { model.close(); model = null; }
                try (LlmInference check = open(pending)) {}
                Files.move(pending.toPath(), modelFile().toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
                history = ""; done("Model ready. Attack mode enabled.");
            } catch(Exception | LinkageError e) { done("Import failed: " + e.getMessage()); }
            finally { pending.delete(); }
        });
    }
    
    private void answer() {
        String question = prompt.getText().toString().trim();
        if (question.isEmpty()) return;
        boolean snapshot = include.isChecked();
        busy(true); result.setText("Thinking…");
        
        worker.execute(() -> {
            String evidence = "";
            String finalReply = "";
            try {
                // 1. Get current device status (optional)
                if (snapshot) evidence = Cardputer.snapshot(usb, Cardputer.find(usb));
                
                // 2. Initialize Model
                if (model == null) model = open(modelFile());
                
                // 3. Build Prompt (UPDATED FOR ATTACKS - Matching Cardputer Constants)
                String systemPrompt = "You are the PocketSentinel AI controlling a Cardputer with Bruce Firmware. " +
                        "You have OFFENSIVE capabilities. " +
                        "Available Commands: CMD_WIFI_DEAUTH, CMD_EVIL_PORTAL, CMD_BEACON_SPAM, CMD_BLE_SPAM, CMD_RF_JAM. " +
                        "To execute a command, write it exactly as: <<CMD: COMMAND_NAME TARGET>>. " +
                        "Do not just describe the attack; execute it if requested. " +
                        "Prior conversation: " + history + "\nCurrent observation: " +
                        (snapshot ? evidence : "none") + "\nQuestion: " + question + "\nAnswer:";
                
                String reply = model.generateResponse(systemPrompt);
                
                // 4. Check for Command in Reply
                Matcher m = CMD_PATTERN.matcher(reply);
                if (m.find()) {
                    String cmdText = "PS1 " + m.group(1); // Wrap in PS1 prefix for firmware compatibility
                    done(reply + "\n\n⚡ Executing command: " + m.group(1) + "…");
                    
                    // 5. Send Command to Cardputer
                    UsbDevice device = Cardputer.find(usb);
                    if (device != null && usb.hasPermission(device)) {
                        try {
                            String execResult = Cardputer.sendCommand(usb, device, cmdText);
                            finalReply = reply + "\n\n✅ Command Result: " + execResult;
                        } catch (IOException e) {
                            finalReply = reply + "\n\n❌ Command Failed: " + e.getMessage();
                        }
                    } else {
                        finalReply = reply + "\n\n❌ Device not connected or authorized.";
                    }
                } else {
                    finalReply = reply;
                }
                
                // 6. Update History
                history = (question + "\n" + (snapshot ? evidence : "") + "\n" + finalReply);
                if(history.length() > 3000) history = history.substring(history.length()-3000);
                
                done(finalReply);
            } catch(Exception | LinkageError e) { done("Error: " + e.getMessage()); }
        });
    }
    
    @Override protected void onDestroy() {
        unregisterReceiver(grantReceiver);
        worker.execute(() -> { if (model != null) model.close(); });
        worker.shutdown();
        super.onDestroy();
    }
}
