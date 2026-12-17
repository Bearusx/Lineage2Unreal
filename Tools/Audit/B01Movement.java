import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import net.sf.l2j.Config;
import net.sf.l2j.gameserver.enums.GeoType;
import net.sf.l2j.gameserver.geoengine.GeoEngine;

/** Run against the installed aCis jar inside the isolated directory made by b01_movement.py. */
public class B01Movement {
    public static void main(String[] args) throws Exception {
        Config.GEODATA_TYPE = GeoType.L2OFF;
        Config.GEODATA_PATH = "./cells/";
        GeoEngine engine = new GeoEngine();
        for (String line : Files.readAllLines(Path.of("routes.txt"))) {
            String[] parts = line.split(" ");
            int[] p = Arrays.stream(parts, 1, 7).mapToInt(Integer::parseInt).toArray();
            if (!engine.hasGeo(p[0], p[1]) || !engine.hasGeo(p[3], p[4]))
                throw new IllegalStateException("Missing geodata for " + line);
            int from = engine.getHeight(p[0], p[1], p[2]);
            int to = engine.getHeight(p[3], p[4], p[5]);
            if (parts[0].startsWith("panel-"))
                System.out.printf("HEIGHT %s %d %d %d%n", parts[0], from, to, p[2]);
            boolean forward = engine.canMoveToTarget(p[0], p[1], p[2], p[3], p[4], p[5]);
            boolean reverse = engine.canMoveToTarget(p[3], p[4], p[5], p[0], p[1], p[2]);
            System.out.printf("ROUTE %s %b %b%n", parts[0], forward, reverse);
        }
    }
}
