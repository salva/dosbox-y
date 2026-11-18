import java.awt.Font;
import java.awt.GraphicsEnvironment;
import java.awt.image.BufferedImage;
import java.util.List;
import java.util.Locale;
import javax.swing.JLabel;
import javax.swing.SwingUtilities;

/** Composition-only check: no display, Ghidra classes, or application startup. */
public class ZeroNativeFontProbe {
    public static void main(String[] args) throws Exception {
        if (!GraphicsEnvironment.isHeadless()) {
            throw new AssertionError("font probe requires headless JVM");
        }
        SwingUtilities.invokeAndWait(() -> {
            var families = List.of(GraphicsEnvironment.getLocalGraphicsEnvironment()
                .getAvailableFontFamilyNames(Locale.ROOT));
            if (!families.containsAll(List.of("DejaVu Sans", "DejaVu Sans Mono"))) {
                throw new AssertionError("required physical DejaVu families missing");
            }
            var label = new JLabel("Font readiness");
            var graphics = new BufferedImage(160, 40, BufferedImage.TYPE_INT_RGB).createGraphics();
            try {
                graphics.setFont(new Font(Font.DIALOG, Font.PLAIN, 12));
                if (label.getPreferredSize().width <= 0 || graphics.getFontMetrics().stringWidth(label.getText()) <= 0) {
                    throw new AssertionError("missing Swing or Java2D font metrics");
                }
                graphics.drawString(label.getText(), 0, 20);
            }
            finally {
                graphics.dispose();
            }
        });
        System.out.println("HEADLESS FONT PASS: DejaVu Sans/Mono, EDT JLabel and Java2D Dialog metrics/render");
    }
}
