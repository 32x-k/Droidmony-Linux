## What and why / 変更内容と理由 / 修改内容和理由

<!-- Closes #123 -->

## Tried on / 確認した環境 / 测试环境

<!-- Phone, Android, firmware. Say it if nothing was tried on a phone. / 機種、Android、ファームウェア。実機で試していない場合は、そう書いてください。 / 机型、Android、固件。如果没有在真机上测试，请注明。 -->

## Check / 確認 / 检查

- [ ] `sh build.sh` passes, tests included. / `sh build.sh` がテストも含めて通る / `sh build.sh`通过，包括测试
- [ ] The app reads its text from `strings.xml`, rather than hardcoded strings (`python3 tools/texts.py` checks them). / アプリの文章はコードではなく `strings.xml` に書いてある（`python3 tools/texts.py` で確認できる） / 应用中的文字写在`strings.xml`而不是代码里（可用`python3 tools/texts.py`检查）
- [ ] This change includes no files from firmware or other proprietary sources. / ファームウェアなど、公開が許されていないものを含まない / 不包含固件等不允许公开的内容
- [ ] Third-party code and files are listed in `THIRD_PARTY.md`, and their licenses are compatible with AGPL-3.0. / 第三者のコードやファイルは `THIRD_PARTY.md` に記載し、ライセンスがAGPL-3.0と両立する / 他人的成果已写入`THIRD_PARTY.md`，且许可证与AGPL-3.0兼容
- [ ] If containers are built differently now, there is a new step in `Upgrade.kt`. / コンテナの作りを変えた場合、`Upgrade.kt` に変換処理を追加した / 如果改变了容器的结构，已在`Upgrade.kt`中添加转换步骤
