# Linux でのビルドと起動

[English](BUILD.md) · [简体中文](BUILD.zh.md) · [ライセンスと配布範囲](LICENSE-AUDIT.md)　2027年1月1日更新

QEMU linux-user が ARM64 命令を変換します。ホスト側の操作画面で HarmonyOS を使えます。カーネルはホストの Linux と共通です。

既定の描画方法は ARM64 向けのソフトウェアレンダリングです。ホストの CPU で直接描画する方法も選べます。AMD Strix Halo 向けの RADV は起動時に指定した場合だけ有効です。

新しいディレクトリにクローンし、リポジトリのルートで次のコマンドを実行してください。テストには新しいプロファイルを使います。

## 準備

Linux x86_64 で、非特権ユーザー名前空間、OverlayFS、専用の procfs を使えることが必要です。
開発時は CachyOS、bubblewrap 0.13.1、Clang/LLD 23、Python 3、PySide6、JDK 21 を使いました。
Git、Bash、CMake、Ninja、GCC、G++、LLVM のツール、Kotlin コンパイラー、glslangValidator、curl、GNU tar、xz、patch、bubblewrap と、QEMU のビルドに必要なパッケージを用意してください。
Kotlin はローカルの Gradle 9.4.1 に同梱されたコンパイラーでも構いません。
その場合は必要に応じて `KOTLIN_LIB` に Gradle の lib ディレクトリを指定します。

初回ビルドでは OpenHarmony、QEMU、Alpine、Macmony などのファイルをダウンロードします。

起動ボタンの上で接続方法を選べます。どの描画方法でも、既定でインターネットに接続します。`ip`、`unshare`、`pasta` と `/dev/net/tun` が必要です。外部に接続しない場合は `linux/view --pc native --local` のように指定します。`--offline` で仮想 LAN も無効にすると、初期設定のネットワーク選択画面で先に進めないことがあります。

## 初回セットアップ

新しくクローンしたリポジトリのルートで、標準の ARM64 描画とホストの CPU による直接描画のどちらか一方の手順を実行してください。
どちらの手順でも `/path/to/firmware.zip` を手元のファームウェアのパスに置き換えてください。

```sh
./setup /path/to/firmware.zip
./start
```

ホストの CPU で直接描画する場合は、Mesa Lavapipe をインストールしてから次のコマンドを実行します。

```sh
./setup --native /path/to/firmware.zip
./start --pc native
```

次回からは標準の ARM64 描画なら `./start`、ホストの CPU で直接描画するなら `./start --pc native` で操作画面を開けます。

既定ではゲストがインターネットに接続します。
仮想 LAN だけを使う場合は、起動コマンドの末尾に `--local` を付けます。
起動コマンドで操作画面が開いたら、起動ボタンの上で接続方法を選び、起動ボタンを押してください。
操作画面を閉じてもゲストは動き続けるので、終了するときは `linux/stop pc` を実行します。

- **起動状況の表示**は、操作画面で F9 を押すと切り替えられます。
- **監視画面**を開くには、別のターミナルで `python3 linux/monitor.py` を実行してください。起動の進み具合、プロセスの状態、CPU とメモリの使用量を確認できます。

標準の手順でセットアップした後にホストの CPU で直接描画するには、Mesa Lavapipe をインストールし、`linux/lavapipe` を実行してください。

## 個別にビルドしてテストする場合（セットアップ済みなら不要）

まず、仮想セキュリティチップ用のドライバーをビルドしてください。`linux/chip` は OpenHarmony のソースと libc++ のヘッダーを取得し、SHA-256 を照合してから `/usr/bin` のコンパイラーでビルドします。

```sh
linux/chip
```

次のビルドとテストも、ファームウェアを用意する前に実行できます。

```sh
DM_QEMU_LTO=0 linux/build
linux/test
linux/test-tb
linux/test-status
linux/test-view
linux/test-language
linux/test-clean
linux/test-board
```

## ファームウェアの展開と初回起動

ファームウェアの入手・使用は自己責任でお願いします。
信頼できないイメージは実行しないでください。
検証対象は MateBook Pro HAD-W24 7.0.0.105 SP10 です。
ファームウェアは自動でダウンロードされません。`/path/to/local-package.zip` を、手元のファイルのパスに置き換えてください。
アーカイブは約12 GBで、展開やプロファイルにも空き容量が必要です。

```sh
linux/firmware extract /path/to/local-package.zip build/linux/stock
linux/firmware loader build/linux/stock/root build/linux/loader
linux/drivers
linux/software
linux/test --stock build/linux/stock/root --loader build/linux/loader --software --board --audio --network
linux/test-boot --renderer arm64 --timeout 540
```

最後のコマンドは一時プロファイルで起動し、言語選択画面が開くとゲストを終了します。

次のコマンドで操作画面を開き、接続方法を選んで起動ボタンを押してください。

```sh
linux/view --pc arm64 --profile arm-demo
```

操作画面を閉じてもゲストは動き続けます。この例では `linux/stop arm-demo` で終了できます。別のプロファイルを使った場合は `arm-demo` をその名前に置き換えてください。

### x86_64 CPU 描画（任意・実験中）

`linux/software` まで実行したら、ホストに Mesa Lavapipe（`libvulkan_lvp.so`。Arch 系では `vulkan-swrast`）と readelf を用意します。
ゲストとホストがアドレス空間を共有するため、信頼できるイメージ専用です。
個人情報を入力せず、新しいテスト用プロファイルを使用してください。

```sh
linux/lavapipe
linux/lavapipe --batch
linux/test-render-licenses --mode normal
linux/test-render-licenses --mode batch
linux/test --stock build/linux/stock/root --loader build/linux/loader --software --native-cpu --batch
linux/test-boot --renderer native --timeout 540
linux/view --pc native --profile cpu-demo --seconds 1800
```

最後のコマンドでウィンドウを開き、起動ボタンを押します。まとめて描画命令を送る実験には `env DM_BATCH=1 linux/view --pc native --profile batch-demo` を使います。
描画に失敗したら `--pc arm64` で起動し直してください。

自動テストは言語選択までです。手動では新しいプロファイルを使い、`linux/view --pc native --local --profile offline-demo --seconds 1800` と同じ構成で、初期設定からデスクトップまで進みました。HUAWEI ID のログイン画面で「Create account or reset password」→「Maybe later」→「Don’t use HUAWEI ID」を選びました。

### AMD RADV

GPU を使わずに起動条件の判定だけを試すには `linux/test-igpu-guard` を実行してください。
`linux/software` までの作業に加え、ホスト側に Mesa RADV、libdrm_amdgpu の開発ファイル、Linux UAPI ヘッダー、pkg-config が必要です。

```sh
linux/lavapipe --igpu
linux/test-render-licenses --mode igpu
linux/test-igpu-guard
```

次のコマンドで操作画面を開き、起動ボタンを押すと GPU を使います。信頼できるイメージと新規のテスト用プロファイルだけを使ってください。
ホストの render node をゲストに公開します。GPU 利用中の他の作業に影響することがあります。

```sh
linux/view --pc igpu --profile radv-demo
```

起動のたびに次の3点を確認します。

1. 展開記録に `HAD-W24 7.0.0.105` とあるか。この記録だけでは SP 番号やイメージの真正性はわかりません。
2. 利用可能な AMD Strix Halo（`1002:1586`）の描画ノードが1つだけあり、amdgpu と RADV を使えるか。
3. DMA-BUF でメモリを共有でき、画像の配置が正しいか。一時的なゲストで 4,096 画素を正しく描画できるか。

失敗時は PC を起動しません。ログの場所はボタンにマウスを合わせると表示されます。CPU に戻すには `linux/view --pc arm64 --profile arm-demo` を使います。
DM_FAST、DM_BATCH との併用はできません。検査合格後もドライバー停止や描画異常は起こり得ます。

### 任意のメモリ・圧縮処理の高速化

```sh
python3 -B linux/fast_layer.py
linux/test-fast
env DM_FAST=1 linux/test-boot --renderer arm64 --timeout 540
```

初回はスクリプトで指定したバージョンの zlib と MiniZip を取得します。純正 zlib のコピーを書き換えずに、
ゲスト用フォールバックをソースから作ります。純正ローダーとスタブにはファームウェアのバージョンに応じた処理が必要です。
検証対象外のファームウェアでは使えません。標準起動には影響しません。

## ウィンドウの表示言語

操作画面と監視画面の表示言語はホストの言語に合わせて決まります。対応言語は日本語、英語、簡体字中国語です。ほかの言語では英語で表示します。

ウィンドウごとに言語を指定するには、`--lang ja`（日本語）、`--lang en`（英語）、`--lang zh`（簡体字中国語）のいずれかを付けてください。たとえば `linux/view --lang zh` で操作画面を簡体字中国語で開けます。HarmonyOS 内の言語は変わりません。コマンドのヘルプと診断メッセージは英語です。

## 操作画面と監視画面を別々に開く

ARM64 向けの CPU 描画で起動し、プロセスと画面を別々に見るには、次の3行をそれぞれ別のターミナルで実行します。

```sh
linux/boot pc 900
python3 linux/monitor.py
linux/view
```

- `linux/boot [名前 [秒数 [arm64|native|igpu [none|local|internet]]]]` の既定値は `pc 900 arm64 internet` です。
- `env DM_WORKERS=4 linux/boot pc 900 arm64` のように Mesa のワーカー数を 1〜8 から選べます。既定値は 4 です。
- `python3 linux/monitor.py` で監視画面を開きます。左の丸が点灯すると、そのプロセスが動いています。初期化の途中でも点灯します。
- `linux/view` の初期状態はタッチ操作です。左クリックとドラッグで指の操作、右クリックで戻るキーを送ります。アプリがキーを無視する場合は画面上の戻るボタンを使います。
- F8 でタッチとマウスを切り替えます。`linux/view --mouse` では最初からマウスを使います。ゲスト側のカーソルが動き、ボタンとホイールの入力を受け取ります。ステータスを展開して「消灯」を押すと画面が消えます。復帰は画面中央の「画面を点灯」を押してください。ステータスを隠していても点灯できます。F12 でも切り替えられます。ホスト全体の入力は取得しません。
- 操作画面で F9 を押すと、起動状況の表示と非表示を切り替えられます。クリックで縮小・展開、ドラッグで移動できます。`linux/view --no-status` で最初から隠せます。
- 上の例では `linux/stop pc` でゲストを終了します。電源オフが完了すると起動コマンドは 0 を返します。時間上限は 124、Ctrl+C は 130、監視エラーやリソース上限などは 125 です。時間切れや中断時も電源オフを要求し、最大 45 秒待ちます。
- 143 は終了シグナル（SIGTERM）を受けた場合のコードです。ランチャーごと強制的に止まると終了記録が残らず「監視データの更新待ち」と表示される場合があります。
- 初期設定からやり直すには、新しいプロファイル名を指定します。同じプロファイルを同時に2回起動することはできません。

### 通信と音声

| 起動引数 | 接続先と制約 |
| --- | --- |
| `none` | 仮想LANを追加しません。 |
| `local` | 分離したネットワーク名前空間で仮想の有線LANを表示します。ホストの回線や外部DNSは利用できません。 |
| `internet` | 既定値。`pasta` を使ってホスト経由で IPv4 通信を行います。準備に失敗した場合は起動を中止します。 |

仮想LANには `ip` と `unshare`、外部通信にはさらに `pasta`、`/dev/net/tun` が必要です。
`internet` ではゲストOSやアプリが識別子などを外部に送る可能性があります。
ホストと同じ LAN 上の機器にも接続できます。ホストへのポート転送はありません。
`linux/net-status matepc --samples 3` は該当端末の外部通信モードで通信量と接続数のみ確認します。
相手先での受信や認証成功は判定できません。`linux/test-lan` でローカル通信を、
`linux/test-lan --pasta` で外部へのリクエストを出さずに名前空間の構成を調べられます。

初期設定では音声がオフになっています。再生を試す場合は、次の2行を別々のターミナルで実行します。

```sh
env DM_AUDIO=1 linux/boot matepc 7200 arm64 local
linux/sound matepc
```

ゲストの音声出力を48 kHz、16ビット、ステレオに変換し、専用のFIFOからホストの
`pw-cat` に渡します。マイク入力には対応しません。`linux/sound` を止めてもゲストは継続します。

### ステータスの読み方

起動の進み具合は、本家の `Startup.kt` と同じ方法で計算します。`init` が開始した
サービス数（上限140件）と `bootevent` の達成率を使います。経過時間は計算に含めません。
OS の `bootevent.boot.completed` に `true` が返るまで最大 99% です。
まだ黒いフレームしか届いていない場合は「OS 起動完了・画面待ち」と表示します。

起動後は上流の `Rate.kt` に合わせ、直近 4 回のフレームカウンターと時刻から FPS を求めます。
同じ画面を再送した場合も1フレームに数えます。300 ms 以上新しいフレームがないときは 0 FPS です。
静止画面のまま処理が続くこともあります。折れ線は直近 48 秒の推移です。
CPU 使用率は、利用できる全論理コアの合計を 100% として表示します。メモリは上流と同じく各プロセスの
`RssAnon + VmSwap` の合計です。共有ページの重複があり、ホストの実メモリ使用量とは一致しません。
温度や消費電力、通信速度は表示していません。


## ファイルの扱い

- 展開したファームウェアは `build/linux/stock` から読み取ります。ローダーの作業コピーは `build/linux/loader` に保存します。
- `build/linux/chip` は PIN 認証、ユーザー認証、鍵管理のドライバーを格納するディレクトリです。`linux/chip` は既存のディレクトリを上書きしません。作り直す場合は別の作業ツリーを使ってください。
- 初回の起動時に `build/linux/profiles/<名前>/msh_tee` を新規作成します。これはソフトウェアによる模擬デバイスです。実機のセキュアハードウェアと同等の保護はありません。個人情報や実際のアカウントは入力しないでください。
- 仮想 PC の識別子を `virtual-pc` に保存します。`board-version`、`msh_tee`、`data` と一緒にプロファイル全体を保管してください。
- 実機のTEEやメーカーの端末証明書はありません。通常のアプリからの `TEEC_InitializeContext` は `TEEC_FAIL` を返します。実機向けのアクティベーションに成功したことを示す機能はありません。
- `build/linux/profiles/<名前>/data` はその端末の書き込み先です。初回アプリ登録の結果もここに保存します。
- `build/linux/sessions/latest` は表示対象のセッション名です。各プロファイルの `session` はその端末の最新の起動を指します。`env DM_PRIVATE=1 linux/boot …` は表示対象を切り替えません。
- セッション内の `tasks.log` はプロセス一覧、`services.log` は描画ライブラリと待機状態、`inspect.log` は検査用シェルの出力、`meter` は負荷の記録です。操作画面は実行中の `frame.live` を参照します。監視画面ではそのヘッダーだけを読み取ります。
- PCの通常終了時は `arena` と画面データを削除します。PC起動中は `frame.ppm` を出力しません。強制終了やホスト障害で後処理が実行できなかった場合には、一時ファイルが残ることがあります。
- `linux/clean` で整理対象を確認し、`linux/clean --apply` で削除できます。対象は終了記録があり、現在の表示対象でも各プロファイルの直近の起動でもないセッションです。使用中のディレクトリ、未知のファイルを含むもの、プロファイル本体、ファームウェアは対象外です。
- ファームウェア、プロファイル、個人情報を含む画面、ログは公開しないでください。ビルド成果物は Git 管理外です。

## 謝辞と使用ソフトウェア

移植元は [NarYuki/Droidmony](https://github.com/NarYuki/Droidmony/tree/69eb2390e1f826e44ee45b132f835c937bf48ecd) です。
HarmonyOS の起動を支えるランタイム、Binder、仮想デバイス、ファームウェア処理を公開し、改善を重ねてきた開発者と貢献者の皆さんに感謝します。

[HansonHe-UW/Macmony](https://github.com/HansonHe-UW/Macmony) からは CPU 描画用のアダプターとテスト、Alpine パッケージの一覧を利用し、仮想マウントの扱いも参考にしました。
本家が着想を得た [tiann/iDroid](https://github.com/tiann/iDroid) にも感謝します。

| 用途 | 主なソフトウェア |
| --- | --- |
| ARM64 命令の実行 | QEMU linux-user、TCG |
| プロセスとファイルの分離 | Linux、bubblewrap、OverlayFS |
| CPU 描画 | Mesa Lavapipe、LLVM、Vulkan-Headers、Alpine Linux |
| ウィンドウと入力 | Python、Qt、PySide6 |
| 音声と仮想ネットワーク | PipeWire、pasta、iproute2 |
| ビルドとアーカイブ処理 | Clang、LLD、CMake、Ninja、Kotlin、JDK、GNU tar、xz、zlib |

[英語の謝辞と依存一覧](../THIRD_PARTY.md#linux-x86_64-port) と [ライセンスの確認表](LICENSE-AUDIT.md) に、使用したバージョンと配布条件をまとめています。
