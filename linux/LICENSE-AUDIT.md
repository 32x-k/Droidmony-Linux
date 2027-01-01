# Linux 移植に伴うライセンスと配布範囲

2027年1月1日現在、[Droidmony 69eb239](https://github.com/NarYuki/Droidmony/tree/69eb2390e1f826e44ee45b132f835c937bf48ecd) からの変更を対象に、配布するファイルと各ライセンスの適用範囲をまとめました。

## 公開範囲

Linux への移植で追加したのはソースコード、パッチ、ビルド手順、テスト、文書、ライセンス原文です。生成した実行ファイル、ファームウェア、SDK、抽出済みのライブラリ、個人の作業データは含めていません。

本家から引き継いだ Git 履歴、`gradle/wrapper/gradle-wrapper.jar`、`tools/inside.zip` はそのまま残しています。本家の自動処理は `.github/upstream-workflows` に移して無効にしました。

移植部分には原則として [AGPL v3](../LICENSE) が適用されます。以下に、追加の許諾と第三者のコードに適用される条件を示します。
[依存一覧](../THIRD_PARTY.md) と [Apache License 2.0](../licenses/Apache-2.0.txt) を参照してください。

描画関連では CPU 描画と Strix Halo 向け RADV 描画のソース、QEMU からアダプターを読み込む処理を含めました。
QEMU からゲストのシステムコールを転送する処理と、必要に応じて有効にできるメモリ操作・圧縮処理の高速化コードも含みます。

## 利用前に確認すること

HAD-W24 SP10 の HwStartupGuide.hap 内の HarmonyOS Software License and Service Agreement
（2026-06-28）の第3条には端末の制限があり、第4条には開発・複製・配布・改変等に関する条件があります。
手元のファイルを使う場合も、端末、用途、地域に応じた条件や別契約の有無を確認してください。
通常の起動手順でも、純正ローダーを加工し、設定を生成し、純正ライブラリにリンクします。
HarmonyOS と SDK には、それぞれの利用条件が適用されます。

- `linux/chip` は [本家のソース一覧](../chip/sources.txt) にある OpenHarmony のコードに [本家のパッチ](../chip/msh.patch) を適用し、PIN 認証、ユーザー認証、鍵管理のドライバーをビルドします。生成したドライバーは配布しません。
- `linux/sysroot` は Alpine の musl-dev と linux-headers を取得してハッシュを照合します。`--chip` を指定すると openssl-dev のヘッダーも取得します。
- linux/fast_layer.py は任意機能です。公開 zlib 1.3.1 系と MiniZip のソースを別途取得します。
  テスト対象は展開、圧縮、チェックサムと一部のエラーです。全 API の同一性は未確認です。
- ファームウェア、鍵、ログ、個人情報を含む画面、作業用データ、取得した外部コードをプルリクエストに含めないでください。

## Mesa 描画のライセンス

- 新規に作成した `linux/lvp.c`、`linux/lvp.py`、`linux/lvp_batch.h`、`linux/radv_caps.h` の独自部分は AGPL-3.0-only または [MIT](../licenses/Renderer-MIT.txt) を選択できます。QEMU と組み合わせる場合には MIT を使用します。この追加許諾は他者のコードには及びません。
- [Khronos vk.xml](https://github.com/KhronosGroup/Vulkan-Headers/blob/b5c8f996196ba4aa6d8f97e52b5d3b6e70f7e4e2/registry/vk.xml) は Apache-2.0 OR MIT のうち [MIT](../licenses/Khronos-MIT.txt) を選択。XML のハッシュを固定し、生成ソースとアダプターの両側に両者の表示・許諾文を保持します。
- Apache-2.0 の Vulkan C ヘッダーはレイアウト検査、独立プロセスの row-probe、ゲストの既存ドライバー等に使用します。QEMU がロードするアダプターの型定義は XML から独立生成します。検査用オブジェクトはリンクしません。
- Macmony の変換処理とテスト、rows.hpp を参考にしたレイアウト、変換後の gralloc 等は上の MIT 追加許諾の範囲外です。元の AGPL と各部品の条件を維持してください。
- 同一プロセスで QEMU と専用アダプターが関数と引数構造を共有します。[QEMU の全体条件](https://www.qemu.org/docs/master/about/license.html) は GPL v2 で、[AGPL v3 第13条](https://spdx.org/licenses/AGPL-3.0-only.html) の GPL v3 向け特則には依存しません。
- 描画アダプターはソースコードのみを配布します。検証環境の Mesa Lavapipe は libLLVM（Apache-2.0 WITH LLVM-exception）や libSPIRV-Tools（Apache-2.0）等を使用します。依存先は OS と Mesa のビルドで変わります。[Apache の互換性説明](https://www.apache.org/licenses/GPL-compatibility) も確認してください。バイナリ、コンテナ、ライブラリ一式の配布は本確認の対象外です。
- `linux/test-render-licenses` はライセンス表記と、ビルド時に参照するヘッダー、直接リンクするライブラリを検査します。第三者の権利、間接依存の完全な適合性や OS の利用許諾は判定しません。

### AMD GPU での描画に必要なライブラリ

- [Mesa RADV](https://docs.mesa3d.org/license.html) はホストにインストールした `libvulkan_radeon.so` を使います。Mesa はファイルごとに条件が異なります。ホストのドライバーや生成済みバイナリは同梱しません。
- ホスト側の row-probe と scanout は [libdrm_amdgpu](https://gitlab.freedesktop.org/mesa/drm) を使用。検査環境の libdrm 2.4.134 の amdgpu.h、amdgpu_drm.h は MIT 形式の表示を確認。Linux の dma-buf.h は [GPL-2.0 WITH Linux-syscall-note](https://www.kernel.org/doc/html/latest/process/license-rules.html) です。これらのヘッダーは同梱しません。
- radv.py は Macmony で変換した本家 ICD に適用します。ゲスト側の変更、DMA-BUF 関連ヘルパー、上流由来の記述は追加 MIT 許諾の対象外です。caps_test.c の公式ヘッダー使用は単体テストに限定します。
- RADV 単体は `linux/lavapipe --igpu` の後に `linux/test-render-licenses --mode igpu` で検査します。引数なしの検査では CPU 描画、バッチ処理を使う CPU 描画、RADV 描画の3構成がすべて必要です。

## QEMU

[使用した QEMU の LICENSE](https://github.com/qemu/qemu/blob/d82d183997549b1c62836a19621dad1cb48fbaf5/LICENSE) と各ファイル冒頭を照合した。[QEMU の説明](https://www.qemu.org/docs/master/about/license.html)でも本体全体は GPL v2、部分には個別条件がある。以下はパッチが触れる原本の分類。表のパッチ名は linux/qemu- と .patch を省略した。

| 対象 | パッチ | 適用条件 | 原本の表示 |
|---|---|---|---|
| accel/tcg/tb-maint.c | aarch64 | LGPL-2.1-or-later | © 2003 Fabrice Bellard |
| linux-user/aarch64/cpu_loop.c | aarch64 | GPL-2.0-or-later | © 2003–2008 Fabrice Bellard |
| accel/tcg/cpu-exec-common.c | tb | LGPL-2.1-or-later | © 2003–2005 Fabrice Bellard |
| accel/tcg/cpu-exec.c | tb、speed | LGPL-2.1-or-later | © 2003–2005 Fabrice Bellard |
| accel/tcg/internal-common.h | tb | LGPL-2.1-or-later | © 2003 Fabrice Bellard |
| accel/tcg/meson.build | tb | GPL-2.0-or-later | 個別記載なし。QEMU LICENSE 第2項の既定条件 |
| target/arm/internals.h | tb | GPL-2.0-or-later | © 2014 Linaro Ltd |
| target/arm/tcg/hflags.c | tb | GPL-2.0-or-later | SPDX 表示 |
| target/arm/tcg/translate-a64.c | speed | LGPL-2.1-or-later | © 2013 Alexander Graf |
| target/arm/helper.c | speed | GPL-2.0-or-later | SPDX 表示 |

[GPL v2](../licenses/GPL-2.0.txt) と [LGPL v2.1](../licenses/LGPL-2.1.txt) は使用した QEMU の COPYING と COPYING.LIB を保持したもの。差分の説明と日付はパッチの先頭にある。適用済み QEMU ソースを別途配布する場合は各変更ファイルにも改変表示を確認する。今回は差分のみ。

### Alpine パッケージの記録

Macmony の [tools/mesa.lock](https://github.com/HansonHe-UW/Macmony/blob/755ca9efca03c82ad963344f9f8c7cf9d530b7f7/tools/mesa.lock) と手元の Alpine 3.22 aarch64 パッケージ全 25 件の SHA-256 を照合し、.PKGINFO の申告値を転記した。取得単位の記録であり、全ライブラリに個別適用される条件や例外を表すものではない。

| パッケージ | バージョン | license 欄 |
|---|---|---|
| eudev-libs | 3.2.14-r5 | GPL-2.0-or-later |
| libbsd | 0.12.2-r0 | BSD-3-Clause |
| libdrm | 2.4.124-r0 | MIT |
| libexpat | 2.11.0-r0 | MIT |
| libffi | 3.8.3-r0 | MIT |
| libgcc | 14.2.0-r6 | GPL-2.0-or-later AND LGPL-2.1-or-later |
| libmd | 1.1.0-r0 | BSD-3-Clause AND BSD-2-Clause AND ISC AND Beerware AND Public Domain |
| libpciaccess | 0.18.1-r0 | X11 |
| libstdc++ | 14.2.0-r6 | GPL-2.0-or-later AND LGPL-2.1-or-later |
| libx11 | 1.8.11-r0 | X11 |
| libxau | 1.0.12-r0 | MIT |
| libxcb | 1.17.0-r0 | MIT |
| libxdmcp | 1.1.5-r1 | MIT |
| libxml2 | 2.13.9-r2 | MIT |
| libxshmfence | 1.3.3-r0 | MIT |
| llvm20-libs | 20.1.8-r0 | Apache-2.0 |
| mesa-vulkan-swrast | 25.1.9-r0 | MIT AND SGI-B-2.0 AND BSL-1.0 |
| musl | 1.2.5-r13 | MIT |
| spirv-tools | 1.4.313.0-r0 | Apache-2.0 |
| vulkan-headers | 1.4.313.0-r0 | Apache-2.0 |
| vulkan-loader | 1.4.313.0-r0 | Apache-2.0 |
| wayland-libs-client | 1.23.1-r3 | MIT |
| xz-libs | 5.8.5-r0 | GPL-2.0-or-later AND 0BSD AND Public-Domain AND LGPL-2.1-or-later |
| zlib | 1.4-r0 | Zlib |
| zstd-libs | 1.6.0-r1 | BSD-3-Clause OR GPL-2.0-or-later |
