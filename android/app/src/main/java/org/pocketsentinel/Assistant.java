package org.pocketsentinel;

import android.hardware.usb.*;
import android.os.SystemClock;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.regex.*;

final class Cardputer {
    private static final byte[] REQUEST = "PS1 SNAPSHOT\n".getBytes(StandardCharsets.US_ASCII);
    private static final Pattern RESULT = Pattern.compile("(?m)^(?:# )?PS1 (\\d{1,10}) (\\d{1,10}) ([01]) (-?\\d{1,3})\\r?$");

    // === Attack command prefixes ===
    public static final String CMD_WIFI_DEAUTH = "CMD_WIFI_DEAUTH ";
    public static final String CMD_BEACON_SPAM = "CMD_BEACON_SPAM ";
    public static final String CMD_EVIL_PORTAL = "CMD_EVIL_PORTAL ";
    public static final String CMD_BLE_SPAM = "CMD_BLE_SPAM ";
    public static final String CMD_BADUSB = "CMD_BADUSB ";
    public static final String CMD_RF_JAM = "CMD_RF_JAM ";
    public static final String CMD_STOP = "CMD_STOP ";

    static UsbDevice find(UsbManager manager) {
        for (UsbDevice device : manager.getDeviceList().values()) {
            // Vendor 0x303a (Adafruit/Feather), Product 0x1001 (Huzzah ESP32)
            // Adjust IDs if your specific hardware differs slightly.
            if (device.getVendorId() == 0x303a && device.getProductId() == 0x1001) return device;
        }
        return null;
    }

    static String snapshot(UsbManager manager, UsbDevice device) throws IOException {
        if (device == null || !manager.hasPermission(device)) throw new IOException("Connect and authorize the Cardputer.");
        UsbDeviceConnection link = manager.openDevice(device);
        if (link == null) throw new IOException("Could not open USB.");
        try {
            UsbInterface data = null, control = null;
            for (int i = 0; i < device.getInterfaceCount(); i++) {
                UsbInterface iface = device.getInterface(i);
                if (iface.getInterfaceClass() == UsbConstants.USB_CLASS_CDC_DATA) data = iface;
                if (iface.getInterfaceClass() == UsbConstants.USB_CLASS_COMM) control = iface;
            }
            if (data == null || control == null || !link.claimInterface(data, true))
                throw new IOException("USB CDC interface unavailable.");
            
            UsbEndpoint input = null, output = null;
            for (int i = 0; i < data.getEndpointCount(); i++) {
                UsbEndpoint ep = data.getEndpoint(i);
                if (ep.getType() != UsbConstants.USB_ENDPOINT_XFER_BULK) continue;
                if (ep.getDirection() == UsbConstants.USB_DIR_IN) input = ep;
                else output = ep;
            }
            if (input == null || output == null) throw new IOException("Missing USB endpoints.");
            
            link.controlTransfer(0x21, 0x22, 1, control.getId(), null, 0, 500);
            byte[] buffer = new byte[512];
            
            // Clear buffer
            for (int i = 0; i < 16 && link.bulkTransfer(input, buffer, buffer.length, 30) > 0; i++) {}
            
            // Send Snapshot request
            if (link.bulkTransfer(output, REQUEST, REQUEST.length, 1000) != REQUEST.length)
                throw new IOException("Snapshot request failed.");
            
            StringBuilder received = new StringBuilder();
            long end = SystemClock.elapsedRealtime() + 4000;
            
            while (SystemClock.elapsedRealtime() < end && received.length() < 8192) {
                int n = link.bulkTransfer(input, buffer, buffer.length, 300);
                if (n <= 0) continue;
                received.append(new String(buffer, 0, n, StandardCharsets.US_ASCII));
                String snapshot = parseSnapshot(received.toString());
                if (snapshot != null) return snapshot;
            }
            throw new IOException("No snapshot received. Check the firmware and USB data cable.");
        } finally { link.close(); }
    }

    // === NEW METHOD: send attack commands (Fixed Thread.sleep) ===
    static String sendCommand(UsbManager manager, UsbDevice device, String command) throws IOException {
        if (device == null || !manager.hasPermission(device)) throw new IOException("Connect and authorize the Cardputer.");
        UsbDeviceConnection link = manager.openDevice(device);
        if (link == null) throw new IOException("Could not open USB.");
        try {
            UsbInterface data = null, control = null;
            for (int i = 0; i < device.getInterfaceCount(); i++) {
                UsbInterface iface = device.getInterface(i);
                if (iface.getInterfaceClass() == UsbConstants.USB_CLASS_CDC_DATA) data = iface;
                if (iface.getInterfaceClass() == UsbConstants.USB_CLASS_COMM) control = iface;
            }
            if (data == null || control == null || !link.claimInterface(data, true))
                throw new IOException("USB CDC interface unavailable.");
            
            UsbEndpoint input = null, output = null;
            for (int i = 0; i < data.getEndpointCount(); i++) {
                UsbEndpoint ep = data.getEndpoint(i);
                if (ep.getType() != UsbConstants.USB_ENDPOINT_XFER_BULK) continue;
                if (ep.getDirection() == UsbConstants.USB_DIR_IN) input = ep;
                else output = ep;
            }
            if (input == null || output == null) throw new IOException("Missing USB endpoints.");
            
            link.controlTransfer(0x21, 0x22, 1, control.getId(), null, 0, 500);
            
            byte[] cmdBytes = (command + "\n").getBytes(StandardCharsets.US_ASCII);
            if (link.bulkTransfer(output, cmdBytes, cmdBytes.length, 1000) != cmdBytes.length)
                throw new IOException("Command send failed.");
            
            // Listen for response
            byte[] buffer = new byte[512];
            long end = SystemClock.elapsedRealtime() + 6000;
            StringBuilder response = new StringBuilder();
            
            while (SystemClock.elapsedRealtime() < end) {
                int n = link.bulkTransfer(input, buffer, buffer.length, 100);
                if (n > 0) {
                    String chunk = new String(buffer, 0, n, StandardCharsets.US_ASCII);
                    response.append(chunk);
                    if (chunk.contains("CMD_RESULT") || chunk.contains("OK") || chunk.contains("ERR")) {
                        break;
                    }
                }
                
                // FIX: Handle Thread.sleep exception
                try {
                    Thread.sleep(10);
                } catch (InterruptedException e) {
                    Thread.currentThread().interrupt();
                    break;
                }
            }
            return response.toString();
        } finally { link.close(); }
    }

    static String parseSnapshot(String received) {
        int newline = received.lastIndexOf('\n');
        if (newline < 0) return null;
        Matcher match = RESULT.matcher(received.substring(0, newline));
        if (!match.find()) return null;
        return "Free heap " + match.group(1) + " bytes. Uptime " + match.group(2) +
            " seconds. Wi-Fi " + ("1".equals(match.group(3)) ?
                "connected. RSSI " + match.group(4) + " dBm." : "disconnected.");
    }
}
