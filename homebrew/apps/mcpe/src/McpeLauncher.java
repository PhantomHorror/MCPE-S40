// SPDX-License-Identifier: MIT
// Shared-launcher configuration. Java 1.3 syntax, default package.
public final class McpeLauncher extends HomebrewMIDlet {
    protected String applicationName() {
        return "Minecraft S40 " + getAppProperty("MIDlet-Version");
    }
    protected String startLabel() {
        return "Play";
    }
    protected String nativeResource() {
        return "/application.bin.parts";
    }
    protected String[] instructions(int inputLayout) {
        if (inputLayout == FirmwareApi.INPUT_QWERTY) {
            return new String[] {
                "Native Minecraft for Nokia Asha 302",
                "W / S: forward / back   A / D: strafe",
                "D-pad: aim   Center or Z: mine / attack",
                "Space: jump / swim   Enter or X: place / use",
                "Q / R: hotbar   E: inventory",
                "Shift: toggle sneak   C: craft",
                "Enter / center: select in menus",
                "Right softkey: pause / back",
                "Worlds: phone storage or SD card",
                "Choose Check firmware, then Play"
            };
        }
        return new String[] {
            "Native Minecraft for S40",
            "Nokia 6300 / 6303 classic",
            "2 / 8: forward / back   4 / 6: strafe",
            "D-pad: aim   Center or 1: mine / attack",
            "5: jump / swim   3: place / use",
            "7 / 9: hotbar   0: inventory",
            "*: sneak   #: craft",
            "Right softkey: pause / back",
            "Worlds: phone storage or SD card",
            "Choose Check firmware, then Play"
        };
    }
    // Bit 0: start in creative mode. Bit 1: peaceful. Editable here.
    protected int nativeOptions() {
        return 0;
    }
}
