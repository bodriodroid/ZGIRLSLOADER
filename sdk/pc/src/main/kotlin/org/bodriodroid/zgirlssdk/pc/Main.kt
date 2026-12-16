package org.bodriodroid.zgirlssdk.pc

import java.awt.GraphicsEnvironment
import kotlin.system.exitProcess

fun main(args: Array<String>) {
    if (args.isEmpty() || args[0] == "gui") {
        if (GraphicsEnvironment.isHeadless()) {
            System.err.println("No display here: use a command (zgirls-sdk help).")
            print(Cli.help())
            exitProcess(if (args.isEmpty()) 0 else 2)
        }
        Gui.open()
        return
    }
    exitProcess(Cli.run(args.toList(), System.out, System.err))
}
