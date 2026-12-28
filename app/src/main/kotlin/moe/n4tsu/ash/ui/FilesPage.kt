package moe.n4tsu.ash.ui

import androidx.activity.compose.*
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.*
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.*
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.*
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import droidmony.*
import droidmony.State
import kotlinx.coroutines.*
import java.io.IOException

@Composable fun FilesPage(d: Device, back: () -> Unit) { val l = LocalLive.current; val c = LocalContext.current; val scope = rememberCoroutineScope(); val tree = remember(d.id) { Tree(c, d.id) }; var path by rememberSaveable { mutableStateOf("") }; var file by rememberSaveable { mutableStateOf<String?>(null) }; var round by remember { mutableIntStateOf(0) }; val bar = remember { SnackbarHostState() }
    val files by produceState<Result<List<Tree.Entry>>?>(null, path, round) { value = withContext(Dispatchers.IO) { runCatching { tree.list(path) } } }
    val up = { path = path.substringBeforeLast('/', "") }; BackHandler(path.isNotEmpty() && file == null) { up() }
    val put = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { u -> if (u != null) scope.launch { val n = c.contentResolver.query(u, arrayOf(android.provider.OpenableColumns.DISPLAY_NAME), null, null, null)?.use { if (it.moveToFirst()) it.getString(0) else null }?.substringAfterLast('/') ?: "file"
        val r = withContext(Dispatchers.IO) { runCatching { tree.write(if (path.isEmpty()) n else "$path/$n") { o -> (c.contentResolver.openInputStream(u) ?: throw IOException(n)).use { it.copyTo(o) } } } }; round++; bar.showSnackbar(r.exceptionOrNull()?.message ?: l.t("$n added", "$n を入れました", "已添加$n")) } }
    file?.let { f -> Editor(d, tree, f, { file = null; round++ }); return }
    Page(t("Files", "ファイル", "文件"), back, "/$path", actions = { IconButton({ put.launch(arrayOf("*/*")) }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_upload_file, t("Add a file to this folder", "表示中のフォルダにファイルを追加", "将文件添加到当前文件夹")) } }, bottom = { SnackbarHost(bar, Modifier.navigationBarsPadding()) }) { p ->
        val r = files; LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(16.dp, p.calculateTopPadding() + 8.dp, 16.dp, p.calculateBottomPadding() + 16.dp), verticalArrangement = Arrangement.spacedBy(ListItemDefaults.SegmentedGap)) {
            val e = r?.getOrNull() ?: emptyList(); val n = e.size + 1; val off = if (path.isEmpty()) 0 else 1
            if (path.isNotEmpty()) item("..") { Entry("..", R.drawable.ic_arrow_upward, "/" + path.substringBeforeLast('/', ""), 0, n) { up() } }
            if (r == null) item { Box(Modifier.fillMaxWidth().padding(48.dp), Alignment.Center) { Busy(36.dp) } } else r.exceptionOrNull()?.let { x -> item { Nothing(R.drawable.ic_lock, t("Not readable", "開けません", "无法打开"), x.message ?: "") } }
            items(e.size, { e[it].name }) { i -> val f = e[i]; Entry(f.name, if (f.folder) R.drawable.ic_folder else R.drawable.ic_draft, (if (f.folder) "" else Meter.size(f.size) + " · ") + (f.link?.let { "→ $it" } ?: java.text.DateFormat.getDateInstance().format(f.time)), i + off, e.size + off) { if (f.folder) path = f.path else file = f.path } } } } }
@Composable private fun Entry(name: String, icon: Int, below: String, i: Int, n: Int, open: () -> Unit) = SegmentedListItem(open, ListItemDefaults.segmentedShapes(i, maxOf(n, i + 1)), colors = ListItemDefaults.segmentedColors(containerColor = MaterialTheme.colorScheme.surfaceBright), leadingContent = { Sign(icon, tint = MaterialTheme.colorScheme.primary) }, supportingContent = { Text(below, maxLines = 1) }) { Text(name) }

@Composable private fun Editor(d: Device, tree: Tree, path: String, close: () -> Unit) { val l = LocalLive.current; val c = LocalContext.current; val scope = rememberCoroutineScope(); val most = 400000; val bar = remember { SnackbarHostState() }; var again by remember { mutableIntStateOf(0) }; var gone by remember { mutableStateOf(false) }; var leave by remember { mutableStateOf(false) }; var menu by remember { mutableStateOf(false) }
    val was by produceState<Result<String?>?>(null, path, again) { value = withContext(Dispatchers.IO) { runCatching { val f = tree.real(path); if (f.length() > most) null else { val b = f.readBytes(); if (b.any { it == 0.toByte() }) null else { val s = String(b); if (s.toByteArray().contentEquals(b)) s else null } } } } }
    var text by remember { mutableStateOf<String?>(null) }; LaunchedEffect(was) { text = was?.getOrNull() }; val changed = text != null && text != was?.getOrNull(); val kept = remember(again) { runCatching { tree.backup(path) != null }.getOrDefault(false) }; val shared = remember(again) { runCatching { tree.shared(path) }.getOrDefault(false) }; val users = Fleet.users(d.id, l.devices).size
    val out = { if (changed) leave = true else close() }; BackHandler { out() }
    if (leave) Sure(t("Discard the changes?", "変更を破棄しますか？", "要放弃更改吗？"), "/$path", t("Discard", "破棄", "放弃"), true, { leave = false }) { close() }
    if (gone) Sure(t("Delete “${path.substringAfterLast('/')}”?", "「${path.substringAfterLast('/')}」を削除しますか？", "要删除“${path.substringAfterLast('/')}”吗？"), "/$path", t("Delete", "削除", "删除"), true, { gone = false }) { scope.launch { val r = withContext(Dispatchers.IO) { runCatching { tree.delete(path) } }; r.exceptionOrNull()?.let { bar.showSnackbar(it.message ?: "$it") } ?: close() } }
    val save = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/octet-stream")) { u -> if (u != null) scope.launch { val r = withContext(Dispatchers.IO) { runCatching { c.contentResolver.openOutputStream(u, "wt")!!.use { o -> tree.real(path).inputStream().use { it.copyTo(o) } } } }; bar.showSnackbar(r.exceptionOrNull()?.message ?: l.t("Saved", "保存しました", "已保存")) } }
    Page(path.substringAfterLast('/'), out, "/$path", actions = { if (changed) FilledIconButton({ scope.launch { val t = text!!; val r = withContext(Dispatchers.IO) { runCatching { tree.write(path) { it.write(t.toByteArray()) } } }; if (r.isSuccess) again++; bar.showSnackbar(r.exceptionOrNull()?.message ?: l.t("Saved; most files are read at the next start.", "保存しました。ほとんどのファイルは次回の起動で反映されます。", "已保存。大多数文件会在下次启动时生效。")) } }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_save, t("Save", "保存", "保存")) }
        IconButton({ menu = true }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_more_vert, t("More", "その他", "更多")) }
        DropdownMenu(menu, { menu = false }, shape = MaterialTheme.shapes.large) { DropdownMenuItem({ Text(t("Save to Android", "Androidに取り出す", "导出到Android")) }, { menu = false; save.launch(path.substringAfterLast('/')) }, leadingIcon = { Sign(R.drawable.ic_download) }); DropdownMenuItem({ Text(t("Back to the original", "元に戻す", "恢复原文件")) }, { menu = false; scope.launch { val r = withContext(Dispatchers.IO) { runCatching { tree.restore(path) } }; again++; bar.showSnackbar(r.exceptionOrNull()?.message ?: l.t("Restored", "元に戻しました", "已恢复")) } }, leadingIcon = { Sign(R.drawable.ic_restart_alt) }, enabled = kept); DropdownMenuItem({ Text(t("Delete", "削除", "删除")) }, { menu = false; gone = true }, leadingIcon = { Sign(R.drawable.ic_delete) }, enabled = !shared) } }, bottom = { SnackbarHost(bar, Modifier.navigationBarsPadding().imePadding()) }) { p ->
        Column(Modifier.fillMaxSize().padding(top = p.calculateTopPadding()).imePadding().padding(horizontal = 16.dp), Arrangement.spacedBy(8.dp)) {
            val note = if (shared) t("Shared with another device. Saving gives this one a copy of its own.", "ほかのコンテナと共有中のファイルです。保存すると、「${d.name}」専用のコピーになります。", "此文件与其他容器共享。保存后，“${d.name}”会使用自己的副本。") else if (users > 0 && !path.startsWith("data/")) t("$users other devices may use this file too.", "「${d.name}」のシステムを使うコンテナが他に${users}個あり、編集内容がそちらにも反映されることがあります。", "另有${users}个容器使用“${d.name}”的系统，修改可能也会影响它们。") else null
            if (note != null) Surface(Modifier.fillMaxWidth(), MaterialTheme.shapes.large, MaterialTheme.colorScheme.secondaryContainer) { Row(Modifier.padding(16.dp, 12.dp), Arrangement.spacedBy(12.dp)) { Sign(R.drawable.ic_info); Text(note, style = MaterialTheme.typography.bodyMedium) } }
            val x = text; if (was == null) Busy(36.dp) else if (x == null) Nothing(R.drawable.ic_draft, t("Not a text to edit", "編集できるテキストではありません", "不是可编辑的文本"), was?.exceptionOrNull()?.message ?: t("It can be taken out to Android with the menu.", "メニューから取り出せます。", "可以从菜单中导出。"))
            else Surface(Modifier.weight(1f).fillMaxWidth(), MaterialTheme.shapes.extraLarge, MaterialTheme.colorScheme.surfaceContainerLowest) { BasicTextField(x, { text = it }, Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp), textStyle = TextStyle(MaterialTheme.colorScheme.onSurface, 12.sp, fontFamily = FontFamily.Monospace, lineHeight = 17.sp), cursorBrush = SolidColor(MaterialTheme.colorScheme.primary)) }
            Spacer(Modifier.height(p.calculateBottomPadding())) } } }
