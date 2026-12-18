import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import net.sf.l2j.gameserver.GameServer;
import net.sf.l2j.gameserver.model.World;
import net.sf.l2j.gameserver.model.actor.Npc;

/** Run in the local gameserver working directory with login and DB up, game stopped. */
public class B01Snapshot {
    public static void main(String[] args) {
        try {
            GameServer.main(new String[0]);
            Thread.sleep(2000);
            var rows = new ArrayList<String>();
            for (var object : World.getInstance().getObjects()) {
                if (!(object instanceof Npc npc)) continue;
                var loc = npc.getSpawnLocation();
                int x = loc.getX(), y = loc.getY();
                if (x < -131072 || x >= -65536 || y < 196608 || y >= 262144) continue;
                rows.add(String.format("%d,%d,%d,%d,%d,%d,%d", npc.getNpcId(), x,y,loc.getZ(),
                    loc.getHeading(),npc.getLeftHandItemId(),npc.getRightHandItemId()));
            }
            rows.sort(String::compareTo);
            rows.add(0,"id,x,y,z,heading,left,right");
            Files.write(Path.of(args[0]), rows);
            System.exit(0);
        } catch (Exception ex) {
            ex.printStackTrace();
            System.exit(1);
        }
    }
}
