package io.github.thermedwolf.clippie.sync

import org.json.JSONException
import org.json.JSONObject
import java.io.File
import java.io.IOException
import java.net.InetAddress

data class SavedDevice(
    val id: String,
    val name: String,
    val look: DeviceLook,
    val sync: Boolean,
    val sharesPrivate: Boolean,
    val takes: Set<String>,
    val address: InetAddress?,
    val port: Int,
)

/** Remembers the user's devices in a file that only Clippie can read. */
class DeviceStorage(private val file: File) {
    fun load(): List<SavedDevice> {
        val devices = try {
            JSONObject(file.readText())
        } catch (_: IOException) {
            return emptyList() // Nothing was saved yet.
        } catch (_: JSONException) {
            return emptyList()
        }
        return devices.keys().asSequence().filter(DeviceIdentity::isId).mapNotNull { id ->
            devices.optJSONObject(id)?.let { readDevice(id, it) }
        }.toList()
    }

    private fun readDevice(id: String, fields: JSONObject) = SavedDevice(
        id = id,
        name = DeviceFinder.cleanName(fields.optString("name")),
        look = DeviceLook.of(fields.optString("kind"), fields.optString("bar"), fields.optString("color")),
        sync = fields.optBoolean("sync", true),
        sharesPrivate = fields.optBoolean("sharesPrivate", true),
        takes = LargeKind.setOf(fields.optString("takes")),
        // Always written as numbers, so this never asks a name server.
        address = fields.optString("address").takeIf { it.isNotEmpty() }?.let(InetAddress::getByName),
        port = fields.optInt("port"),
    )

    /** Replaces the file in one step, so a crash cannot leave half of it. */
    fun save(devices: List<SavedDevice>) {
        val all = JSONObject()
        for (device in devices) {
            all.put(
                device.id,
                JSONObject().put("name", device.name).put("kind", device.look.kind.savedName).put("bar", device.look.barSide.savedName)
                    .put("color", device.look.accent)
                    .put("sync", device.sync).put("sharesPrivate", device.sharesPrivate)
                    .put("takes", device.takes.joinToString(" "))
                    .put("address", device.address?.hostAddress.orEmpty()).put("port", device.port),
            )
        }
        val next = File(file.path + ".new")
        next.writeText(all.toString())
        if (!next.renameTo(file))
            throw IOException("Could not replace ${file.name}")
    }
}
