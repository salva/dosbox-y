/* SPDX-License-Identifier: GPL-2.0-or-later */
import com.sun.net.httpserver.HttpServer;
import com.sun.net.httpserver.HttpsServer;
import com.sun.net.httpserver.spi.HttpServerProvider;
import java.net.InetSocketAddress;
import java.util.ServiceLoader;

/** No server creation, socket, application classes, or module overrides. */
public final class QualifierSpiProbe extends HttpServerProvider {
    private static final String PROPERTY = "com.sun.net.httpserver.HttpServerProvider";
    private static final String DEFAULT = "sun.net.httpserver.DefaultHttpServerProvider";

    @Override public HttpServer createHttpServer(InetSocketAddress address, int backlog) {
        throw new AssertionError("probe must not create a server");
    }

    @Override public HttpsServer createHttpsServer(InetSocketAddress address, int backlog) {
        throw new AssertionError("probe must not create a server");
    }

    private static void require(boolean condition, String message) {
        if (!condition) throw new AssertionError(message);
        System.out.println(message);
    }

    public static void main(String[] args) throws Exception {
        require(args.length == 1, "one probe mode");
        if (args[0].equals("stock")) {
            require(System.getProperty(PROPERTY) == null, "no provider override at startup");
            var stock = HttpServerProvider.provider();
            require(stock.getClass().getName().equals(DEFAULT), "stock uses JDK fallback provider");
            System.setProperty(PROPERTY, QualifierSpiProbe.class.getName());
            require(HttpServerProvider.provider() == stock, "initial stock lookup caches stock and defeats SPI selection");
        } else if (args[0].equals("selected")) {
            require(HttpServerProvider.provider().getClass() == QualifierSpiProbe.class, "SPI selects decorator");
            System.clearProperty(PROPERTY);
            require(HttpServerProvider.provider().getClass() == QualifierSpiProbe.class,
                    "clearing property cannot acquire pristine JDK delegate");
        } else throw new AssertionError("unknown probe mode");

        var type = Class.forName(DEFAULT, false, HttpServerProvider.class.getClassLoader());
        require(!type.getModule().isExported(type.getPackageName(), QualifierSpiProbe.class.getModule()),
                "stock provider package not exported to harness");
        try {
            type.getConstructor().newInstance();
            throw new AssertionError("stock provider unexpectedly accessible");
        } catch (IllegalAccessException expected) {
            System.out.println("public stock constructor refused: " + expected);
        }
        require(ServiceLoader.load(HttpServerProvider.class).stream().noneMatch(p -> p.type() == type),
                "stock provider not exposed through ServiceLoader");
    }
}
