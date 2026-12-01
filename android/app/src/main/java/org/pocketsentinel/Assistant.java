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
    private final BroadcastReceiver grantReceiver = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            UsbDevice device = Cardputer.find(usb);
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
        prompt.setHint("Ask PocketSentinel");
        prompt.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(400)});
        layout.addView(prompt);
        ask = button("Ask", v -> answer());
        button("Clear conversation", v -> { history = ""; result.setText("Conversation cleared."); });
        result = new TextView(this);
        result.setTextIsSelectable(true);
        result.setText(modelFile().isFile() ? "Ready." : "Import a compatible MediaPipe LLM .task model to begin.");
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
            .setModelPath(file.getAbsolutePath()).setMaxTokens(1024).build());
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
                history = ""; done("Model ready.");
            } catch(Exception | LinkageError e) { done("Import failed: " + e.getMessage()); }
            finally { pending.delete(); }
        });
    }
    private void answer() {
        String question = prompt.getText().toString().trim();
        if (question.isEmpty()) return;
        boolean snapshot = include.isChecked();
        busy(true); result.setText("Working offline…");
        worker.execute(() -> {
            String evidence = "";
            try {
                if (snapshot) evidence = Cardputer.snapshot(usb, Cardputer.find(usb));
                if (model == null) model = open(modelFile());
                String reply = model.generateResponse("Explain defensive diagnostics. Use only supplied observations for device facts. " +
                    "Say when measurements are missing. Prior conversation: " + history + "\nCurrent observation: " +
                    (snapshot ? evidence : "none") + "\nQuestion: " + question + "\nAnswer:");
                history = (question + "\n" + evidence + "\n" + reply);
                if(history.length() > 700) history = history.substring(0,700);
                done((snapshot ? "Observed\n" + evidence + "\n\n" : "") + "Model response\n" + reply);
            } catch(Exception | LinkageError e) { done(evidence + "\n" + e.getMessage()); }
        });
    }
    @Override protected void onDestroy() {
        unregisterReceiver(grantReceiver);
        worker.execute(() -> { if (model != null) model.close(); });
        worker.shutdown();
        super.onDestroy();
    }
}
