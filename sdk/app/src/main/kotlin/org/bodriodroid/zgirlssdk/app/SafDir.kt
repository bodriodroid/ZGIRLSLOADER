package org.bodriodroid.zgirlssdk.app

import android.content.ContentResolver
import android.net.Uri
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document
import org.bodriodroid.zgirlssdk.core.SdkException

/**
 * A folder picked with the system file picker (Storage Access Framework): list, read, create sub-folders and write files without any storage
 * permission.  Children are listed once and cached (a provider call per file would make a thousand-frame extraction crawl).
 */
class SafDir(private val cr: ContentResolver, private val tree: Uri, private val docId: String) {
    class Entry(val name: String, val docId: String, val isDir: Boolean, val size: Long)

    private var cache: HashMap<String, Entry>? = null

    private val docUri: Uri get() = DocumentsContract.buildDocumentUriUsingTree(tree, docId)

    private fun children(): HashMap<String, Entry> {
        cache?.let { return it }
        val map = HashMap<String, Entry>()
        val uri = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId)
        cr.query(uri, arrayOf(Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE), null, null, null)?.use { c ->
            while (c.moveToNext()) {
                val name = c.getString(1) ?: continue
                map[name] = Entry(name, c.getString(0), c.getString(2) == Document.MIME_TYPE_DIR, if (c.isNull(3)) 0L else c.getLong(3))
            }
        }
        cache = map
        return map
    }

    fun list(): List<Entry> = children().values.sortedBy { it.name.lowercase() }

    fun dir(name: String): SafDir? = children()[name]?.takeIf { it.isDir }?.let { SafDir(cr, tree, it.docId) }

    /** `a/b/c`: finds or makes each level. */
    fun mkdirs(path: String): SafDir {
        var cur = this
        for (part in path.split('/').filter { it.isNotEmpty() }) {
            cur = cur.dir(part) ?: run {
                val u = DocumentsContract.createDocument(cr, cur.docUri, Document.MIME_TYPE_DIR, part) ?: throw SdkException("cannot create the folder '$part'")
                val id = DocumentsContract.getDocumentId(u)
                cur.children()[part] = Entry(part, id, true, 0L)
                SafDir(cr, tree, id)
            }
        }
        return cur
    }

    /** Writes `path` (with sub-folders) under this folder, replacing a file of the same name. */
    fun write(path: String, bytes: ByteArray) {
        val dirPath = path.substringBeforeLast('/', "")
        val name = path.substringAfterLast('/')
        val dir = if (dirPath.isEmpty()) this else mkdirs(dirPath)
        dir.children()[name]?.let { old ->
            try { DocumentsContract.deleteDocument(cr, DocumentsContract.buildDocumentUriUsingTree(tree, old.docId)) } catch (e: Exception) { /* the new file may get a " (1)" name: acceptable */ }
            dir.children().remove(name)
        }
        // octet-stream: the provider never "corrects" the extension (.dds, .lvl, .foit... are not known mime types)
        val u = DocumentsContract.createDocument(cr, dir.docUri, "application/octet-stream", name) ?: throw SdkException("cannot create '$name'")
        (cr.openOutputStream(u) ?: throw SdkException("cannot write '$name'")).use { it.write(bytes) }
        dir.children()[name] = Entry(name, DocumentsContract.getDocumentId(u), false, bytes.size.toLong())
    }

    fun read(e: Entry): ByteArray {
        val u = DocumentsContract.buildDocumentUriUsingTree(tree, e.docId)
        return (cr.openInputStream(u) ?: throw SdkException("cannot read '${e.name}'")).use { it.readBytes() }
    }

    /** Every file below this folder: (relative path, entry, the folder that holds it). */
    fun walk(prefix: String = "", depth: Int = 16): List<Triple<String, Entry, SafDir>> {
        val out = ArrayList<Triple<String, Entry, SafDir>>()
        if (depth < 0) return out
        for (e in list()) {
            if (e.isDir) out.addAll(SafDir(cr, tree, e.docId).walk("$prefix${e.name}/", depth - 1))
            else out.add(Triple("$prefix${e.name}", e, this))
        }
        return out
    }

    companion object {
        fun fromTree(cr: ContentResolver, tree: Uri) = SafDir(cr, tree, DocumentsContract.getTreeDocumentId(tree))
    }
}
