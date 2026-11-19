/* SPDX-License-Identifier: MIT */
import java.io.FileInputStream;
import java.io.File;
import java.io.InputStream;
import java.lang.reflect.Field;
import sun.misc.Unsafe;

/** Host check of the distributed launcher and its complete native resource. */
public final class CheckPackagedGame {
    public static void main(String[] args) throws Exception {
        // Skip the phone-only MIDlet constructor while retaining the real
        // launcher's virtual method dispatch and the JAR's resource loader.
        Field field = Unsafe.class.getDeclaredField("theUnsafe");
        field.setAccessible(true);
        Unsafe unsafe = (Unsafe) field.get(null);
        HomebrewMIDlet launcher = (HomebrewMIDlet) unsafe.allocateInstance(McpeLauncher.class);
        String resource = launcher.nativeResource();
        InputStream packaged = resource.endsWith(".parts")
                ? new ChunkedResourceInputStream(NativeSession.class, resource)
                : NativeSession.class.getResourceAsStream(resource);
        compare(packaged, new File(args[0]), resource);
        File loader = new File(new File(args[0]).getParentFile(), "rapu.bin");
        compare(NativeSession.class.getResourceAsStream("/rapu.bin"), loader, "/rapu.bin");
        FirmwareProfile asha = FirmwareProfiles.select("Nokia302/15.09");
        if (asha == null || asha.displayWidth != 320 || asha.displayHeight != 240
                || asha.inputLayout != FirmwareApi.INPUT_QWERTY
                || !FirmwareProfiles.RAPU_BOOTSTRAP.equals(asha.bootstrapId))
            throw new AssertionError("Packaged Asha 302 profile is missing or incompatible");
    }

    private static void compare(InputStream packaged, File expectedFile, String resource)
            throws Exception {
        if (packaged == null)
            throw new AssertionError("Launcher resource missing from JAR: " + resource);
        int count = 0;
        try (InputStream actual = packaged; InputStream expected = new FileInputStream(expectedFile)) {
            for (int value; (value = actual.read()) != -1; count++) {
                if (value != expected.read())
                    throw new AssertionError("Native resource differs at byte " + count);
            }
            if (expected.read() != -1)
                throw new AssertionError("Native resource is incomplete");
        }
        if (count == 0)
            throw new AssertionError("Native resource is empty");
        System.out.println("PASS: packaged launcher opens " + resource + " (" + count + " bytes)");
    }
}
