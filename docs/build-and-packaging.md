# 빌드·서명·패키징 및 검증 가이드

본 문서는 `dali-action-provider`의 오버레이 sysroot 구성, `actionc` 코드 생성, 3단계 서명 프로파일, TPK/RPK 패키징 및 `tizen-ornn` 실기 검증 절차를 설명합니다.

---

## 1. 사전 요구 사항 및 Rootstrap 오버레이 (`tizen_10.0`)

`dali-application`이 ACR 이전 단계이므로 `tizen_10.0` 기본 rootstrap 위에 최신 GBS 빌드 산출물을 오버레이하여 `.work/sysroot-x86_64`를 구성합니다.

- **오버레이 포함 패키지**:
  - `dali-application` (v1.2.5)
  - `dali2-ui-foundation`, `dali2-ui-components` (v3.0.4)
  - `capi-appfw-tizen-action` (1.13.1 + `#366301`)
  - `gtest`, `jsoncpp`, `sqlite3`, `rpc-port`, `bundle`, `dlog`, `glib-2.0`
- **오버레이 생성 스크립트**:
  ```bash
  python3 scripts/build_sysroot_overlay.py
  ```
- **툴체인 파일**: `cmake/tizen_x86_64.cmake` (`armv7l`은 [8장](#8-armv7l-크로스-빌드-및-서명-패키징) 참고)

---

## 2. `actionc` C++ 코드 생성

모든 TIDL 인터페이스(`apps/<app>/gen/Impl*.{h,cc}`, 공통 `shared/view-gen/gen/ImplView.{h,cc}`)는 `actionc`로 자동 생성되며 수동 편집을 금지합니다. 생성 결과는 저장소에 있으므로 빌드 중에는 `actionc`가 필요 없습니다. 카탈로그가 바뀌면 카테고리별로 다시 생성합니다.

```bash
python3 scripts/gen_actions.py \
  --catalog-dir /path/to/tizen-action/default-actions \
  --category Tizen.Action.Settings \
  --output apps/settings/gen/ImplSettings
```

`scripts/scaffold_wave1.py`는 Wave 1의 초기 골격 생성용으로 더 이상 쓰지 않습니다(deprecated). 실행하면 현재 앱 소스를 옛 구조로 덮어쓰므로 `--overwrite-packages` 없이는 거부합니다.

### 저장소 밖 경로

| 환경 변수 | 기본값 | 용도 |
| :--- | :--- | :--- |
| `ACTION_CATALOG_DIR` | `~/samba/agent/workspace/tizen-action/default-actions` | 액션 카탈로그(`--catalog-dir`가 우선) |
| `TIZEN_STUDIO_HOME` | `~/tizen-studio` | 크로스 컴파일러, 서명 도구 |
| `TIZEN_STUDIO_DATA` | `~/tizen-studio-data` | 서명 프로파일, 키스토어 |
| `TIZEN_GCC_BIN` | Tizen Studio의 GCC 디렉터리 | 크로스 컴파일러(`-DTIZEN_GCC_BIN=`도 가능)와 ARM 심볼 분리 도구. 지정한 경로에 없으면 오류 |
| `TIZEN_USE_HOST_GCC` | — | `1`이면 `x86_64`를 호스트 GCC로 빌드 |
| `AURUM_UI_BIN` | `tizen-action-examples`의 `aurum-ui` | UI 자동화 도구 |

`x86_64` 기본 컴파일러(GCC 9.2)가 없으면 호스트 `/usr/bin/g++`로 바꾸면서 CMake 경고를 냅니다. 호스트 GCC를 의도했다면 `TIZEN_USE_HOST_GCC=1`을 지정합니다.

---

## 3. 슈퍼빌드 (`-std=c++17 -Wall -Wextra -Werror`)

### 3.1 전체 25개 패키지(TPK 22 + RPK 3) 빌드
```bash
cmake -S . -B /path/to/build-x86_64 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/tizen_x86_64.cmake \
  -DBUILD_TIZEN_APPS=ON \
  -DBUILD_TESTING=OFF \
  -G Ninja

cmake --build /path/to/build-x86_64 -j$(nproc)
```

### 3.2 GTest 단위 테스트 스위트 빌드 및 실행
`BUILD_TESTING=ON`, `BUILD_TIZEN_APPS=OFF`로 구성하면 공통 라이브러리 7개 스위트(`oneui-dali`, `action-core`, `action-core-worker`, `action-ui-refresh`, `action-view`, `service-common`, `plugin-common`) + 22개 앱 도메인 + 3개 독립 플러그인(**총 32개 스위트, 146개 테스트**)을 빠르게 빌드·실행할 수 있습니다.

```bash
cmake -S . -B /path/to/build-tests \
  -DCMAKE_TOOLCHAIN_FILE=cmake/tizen_x86_64.cmake \
  -DBUILD_TIZEN_APPS=OFF \
  -DBUILD_TESTING=ON \
  -DACTION_COMMON_WITH_DALI=OFF \
  -DPLUGIN_COMMON_WITH_TIZEN=OFF \
  -DSERVICE_COMMON_WITH_TIZEN=OFF \
  -G Ninja

cmake --build /path/to/build-tests -j$(nproc)
```

크로스 컴파일된 바이너리는 sysroot 동적 링커를 통해 즉시 실행할 수 있습니다.
```bash
SYSROOT=.work/sysroot-x86_64
LD="$SYSROOT/lib64/ld-linux-x86-64.so.2"
# tizen-core 워커 테스트는 실제 glib 런타임이 필요합니다. sysroot의
# libglib-2.0.so.0은 실행 불가능한 rootstrap 스텁이므로, GBS 캐시의 glib2와
# capi-system-resource RPM을 별도 디렉터리($HOSTRT)에 풀어 앞에 둡니다.
# action-view 테스트에는 rpc-port, bundle, aul, parcel 등의 실제 라이브러리도
# 필요합니다. 같은 GBS chroot에서 함께 가져와 버전을 맞춥니다.
LIBPATH="$HOSTRT/usr/lib64:$SYSROOT/usr/lib64:$SYSROOT/lib64"
for bin in $(find /path/to/build-tests -maxdepth 3 -type f -executable -name "*-tests" | sort); do
  "$LD" --library-path "$LIBPATH" "$bin"
done
```

- 데스 테스트는 `fast` 스타일을 사용합니다. `threadsafe` 스타일은 sysroot 로더 없이 재실행되어 라이브러리를 찾지 못합니다.

---

## 4. 3단계 서명 프로파일

`~/tizen-studio-data/profile/profiles.xml`에 구성된 테스트 서명 프로파일을 패키지마다 필요한 최저 레벨로 자동 선택하거나 `--profile`로 명시합니다. 비밀 정보(키스토어 비밀번호 등)는 출력하거나 저장소에 커밋하지 않습니다.

| 프로파일 | 대표 권한 예시 | 대상 |
| :--- | :--- | :--- |
| `action-provider-test-public` | `appmanager.launch`, `datasharing` | 공개 권한만 쓰는 패키지 |
| `action-provider-test-partner` | `bluetooth.admin` | 파트너 권한 또는 `allow-background-launch`를 선언한 패키지 |
| `action-provider-test-platform` | `appmanager.kill`, `packagemanager.admin`, `volume.set`, `display`, `systemsettings.admin` | 플랫폼 권한 패키지, `providerPrivilegeLevel`이 `platform`인 액션의 제공자 |

> **주의**: `tizen-action` 파서는 패키지 서명 수준이 제공 액션의 요구 수준보다 낮으면 설치를 거부합니다(`requires platform privilege level to provide, but package ... is partner`). 따라서 `package_tpk.py`·`package_rpk.py`·`package_all.py`는 매니페스트 권한, `allow-background-launch`, 카탈로그(`--catalog-dir`)의 `providerPrivilegeLevel` 중 가장 높은 레벨로 서명합니다. 카탈로그에 없는 액션을 제공하면 추측하지 않고 오류로 끝납니다. `--profile`은 이 선택을 모두 덮어씁니다. 카탈로그 RPK는 `platform`으로 서명합니다.

### 비밀번호 파일

`scripts/signing.py`는 비밀번호를 파일에서만 읽습니다. 환경 변수로 다른 파일을 지정할 수 있습니다.

| 비밀번호 | 환경 변수 | 기본 파일 (`ACTION_KEYSTORE_DIR` 기준) |
| :--- | :--- | :--- |
| author | `ACTION_AUTHOR_PASSWORD_FILE` | `author-password.txt` |
| distributor | `ACTION_DISTRIBUTOR_PASSWORD_FILE` | `distributor-password.txt` |

- `ACTION_KEYSTORE_DIR`의 기본값은 `~/tizen-studio-data/keystore/action-provider-tests`이고, `TIZEN_PROFILES_XML`로 `profiles.xml` 위치를 바꿀 수 있습니다.
- **distributor 비밀번호 파일은 처음 한 번 직접 만들어야 합니다**(권한 `0600`). 예전처럼 다른 도구의 소스에서 기본값을 찾지 않으며, 파일이 없으면 서명 전에 오류로 끝납니다.
- Tizen Studio의 `native-signing` 명령은 비밀번호를 명령 인자로만 받아 프로세스 목록에 노출됩니다. 그래서 같은 Java 클래스(`TizenSigner`)를 권한 `0600`의 임시 인자 파일(`java @file`, Java 9 이상)로 실행하고 바로 지웁니다.

### 매니페스트 권한

앱은 `appmanager.launch`와 `datasharing`만 요청합니다. rpc-port·app_control 계약에 필요한 공개 권한입니다. 제공자는 시뮬레이션이라 인터넷·저장소·캘린더·카메라·건강·볼륨 권한을 쓰지 않습니다. 플러그인 RPK는 호출한 프로세스 안에서 실행되므로 자체 권한을 요청하지 않습니다. `.action`의 `requiredPrivileges`는 호출자를 검사하는 값이라 매니페스트와 별개입니다.

---

## 5. 패키징 (TPK · Plugin RPK · Catalog RPK)

### 5.0 전체 일괄 패키징 (`scripts/package_all.py`)
빌드 디렉터리의 매니페스트·실행 파일·플러그인 `.so`를 찾아 22개 TPK, 3개 Plugin RPK, 카탈로그 RPK를 한 번에 서명합니다. `--arch`는 서명 전에 모든 ELF의 클래스·머신을 검사합니다.

```bash
python3 scripts/package_all.py \
  --build-dir /path/to/build-x86_64 \
  --arch x86_64 \
  --out-dir dist/x86_64 \
  --scratch-dir "$SCRATCH"
```

서명 전에 스테이징한 ELF에서 심볼을 분리해 `<out-dir>/.debug/<패키지 ID>/{bin,lib}/<파일>.debug`에 보관하고(`--debug-dir`로 변경) 패키지에는 strip된 파일만 넣습니다. 같은 패키지의 이전 `.debug` 파일만 지우며, 매니페스트의 패키지 ID가 단일 경로 이름이 아니면 패키징을 거부합니다. `armv7l`의 `objcopy`/`strip`은 `--gcc-bin`, `TIZEN_GCC_BIN`, `TIZEN_STUDIO_HOME` 순으로 찾으므로, `-DTIZEN_GCC_BIN=`으로만 컴파일러를 지정했다면 `--gcc-bin`에도 같은 경로를 줍니다. 소스 줄 정보까지 필요하면 `-DCMAKE_BUILD_TYPE=RelWithDebInfo`로 빌드합니다.

`dist/`는 `.gitignore`에 포함되어 있어 서명된 바이너리가 저장소에 커밋되지 않습니다.

### 5.1 카탈로그 RPK
```bash
python3 scripts/package_catalog_rpk.py \
  --output /path/to/org.tizen.action-catalog.rpk
```

### 5.2 앱 TPK (`scripts/package_tpk.py`)
실행 파일은 `bin/`, 플러그인 `.so`는 `lib/`, 액션 스키마는 `res/`에 중복 없이 스테이징한 뒤 `TizenSigner`로 서명하고 ZIP 무결성을 검증합니다.

```bash
python3 scripts/package_tpk.py \
  --manifest "$BUILD/apps/system/tizen-manifest.xml" \
  --bin "$BUILD/apps/system/dali-system-ui" \
  --bin "$BUILD/apps/system/dali-system-service" \
  --lib "$BUILD/apps/system/libbt-volume-plugin-action.so" \
  --lib "$BUILD/apps/system/libnetworkspeaker-plugin-actions.so" \
  --res-dir apps/system/res \
  --output "$OUT/org.tizen.system.tpk" \
  --profile action-provider-test-platform \
  --arch x86_64 \
  --scratch-dir "$SCRATCH"
```

### 5.3 독립 Plugin RPK (`scripts/package_rpk.py`)
```bash
python3 scripts/package_rpk.py \
  --manifest "$BUILD/plugins/app/tizen-manifest.xml" \
  --lib "$BUILD/plugins/app/libplugin-action-tv-app.so" \
  --res-dir plugins/app/res \
  --output "$OUT/org.tizen.plugin.app.rpk" \
  --profile action-provider-test-platform \
  --scratch-dir "$SCRATCH"
```

---

## 6. `tizen-ornn` 설치 및 실기 검증 절차

1. **설치**:
   ```bash
   sdb -s 127.0.0.1:44097 install "$OUT/<pkgid>.tpk"
   sdb -s 127.0.0.1:44097 shell "pkgcmd -l | grep org.tizen."
   ```
2. **BG 액션 및 Plugin 호출** (UI 미기동 확인 포함):
   ```bash
   sdb -s 127.0.0.1:44097 shell "app_launcher -s <pkgid>.service"
   sdb -s 127.0.0.1:44097 shell "action-tool invoke '{\"jsonrpc\":\"2.0\",\"id\":1,\"params\":{\"name\":\"...\",\"appid\":\"<pkgid>.service\",\"arguments\":{}}}'"
   ```
   - `EXECUTE_RATE_LIMITED` 회피를 위해 연속 `action-tool` 호출 시 `1.2s` 간격을 유지합니다.
   - `tizen-ornn`의 `/tmp`가 `noexec` 마운트이므로 셸 스크립트는 반드시 `sh /tmp/<script>.sh`로 실행합니다.
3. **UI 기동 · `Common_View` 3종 · 스크린샷**:
   ```bash
   sdb -s 127.0.0.1:44097 shell "app_launcher -s <pkgid>"
   sdb -s 127.0.0.1:44097 shell "winfo -dump_screen -p /tmp/ -n <name>.png"
   sdb -s 127.0.0.1:44097 pull /tmp/<name>.png /path/to/<name>.png
   ```
4. **로그 검사 및 정리**:
   ```bash
   sdb -s 127.0.0.1:44097 shell "dlogutil -d -v threadtime | grep -E 'DALI_|ONEUI_' | grep -E ' [EF]/'"
   sdb -s 127.0.0.1:44097 shell "rm -f /tmp/*.png /tmp/dlog.txt /tmp/e2e_*.sh"
   ```

---

## 7. 구조화 `dlog` (`DALI_TRACE`) 및 Aurum UI 자동화 검증

### 7.1 `scripts/verify_dlog.py` (로그 시퀀스·장애 검증기)
`dlogutil -v threadtime` 출력에서 `DALI_TRACE` 구조화 이벤트(`evt=<event> app=<pkgid> target=<target> status=<ok|err> detail=<kv>`)를 파싱하고, 크래시(`SIGSEGV`/`SIGABRT`/`backtrace`), `DALI_*`/`ONEUI_*` 예상 외 `E`/`F` 로그, 금지 이벤트(`state_write_err`/`plugin_ipc_err`/`action_err`)를 검사합니다.

```bash
# 단위 테스트 실행
python3 -m unittest discover -s scripts/tests -v

# 정상 경로(happy) 시퀀스 검증
python3 scripts/verify_dlog.py /path/to/settings_dlog.txt \
  --app org.tizen.settings \
  --expect ui_created,ui_nav_selected,state_write_ok

# 부정/장애 주입(negative) 검증 (action_err:err 발행 + 크래시 0건)
python3 scripts/verify_dlog.py /path/to/settings_neg_dlog.txt \
  --app org.tizen.settings \
  --mode negative \
  --expect action_err:err
```

### 7.2 `scripts/verify_aurum_ui.py` (21개 UI 앱 터치·포커스·화면·로그 자동 검증)
`tizen-aurum-ui-automation`의 `aurum-ui`로 세션 상태(`health`), 접근성 트리(`tree`), 원본 해상도 캡처(`takeScreenshot`)를 수행하며, 실제 클릭·`Tab` 포커스·`StateStore` `generation` 확인·`Common_View` 조회·`verify_dlog.py` 검증을 일괄 실행합니다.

```bash
python3 scripts/verify_aurum_ui.py \
  --serial 127.0.0.1:44097 \
  --input-backend auto \
  --apps all \
  --out-dir /path/to/aurum-captures \
  --logs-dir /path/to/aurum-logs \
  --report-json /path/to/aurum-report.json
```

- `--input-backend auto`(기본): 타깃 커널에 `/dev/uinput`이 없으면(예: `tizen-ornn` `6.12.80-tizen-qemu`) Aurum `click`/`key`의 `status=2`(`ensureInputGenerator: -12`) 사유를 기록하고 게스트 Virtio Tablet(`/dev/input/event1`)·Keyboard(`/dev/input/event0`) evdev 입력으로 자동 전환합니다.
- `--skip-trace-sequence`: 재설치 전 환경에서 크래시/`E`/`F`/화면/상태 검증만 수행할 때 사용합니다.
- strict 모드(옵션 미사용)는 **클린 설치 직후** 실행합니다. 일부 컨트롤(예: Camera `2x`)은 절대값을 설정하므로 누적 상태에서는 화면 변화가 없을 수 있습니다.
  ```bash
  sdb -s 127.0.0.1:44097 shell "pkgcmd -u -n <pkgid>"
  sdb -s 127.0.0.1:44097 install "$OUT/<pkgid>.tpk"
  ```
- 2026-12-20 기준 클린 설치 후 strict **21/21 PASS**입니다([보고서](../verification/opus-review-and-tizen-core.md)).
- 실행 종료 시 타깃 `/tmp/*.png`, `/tmp/dlog*.txt` 및 SDB 포트 포워드를 자동 정리합니다.

---

## 8. `armv7l` 크로스 빌드 및 서명 패키징

### 8.1 환경
- **rootstrap**: `~/tizen-studio/platforms/tizen-10.0/tizen/rootstraps/tizen-10.0-device.core` (32비트 ARM, EABI5, softfp)
- **툴체인**: `~/tizen-studio/tools/arm-linux-gnueabi-gcc-14.2/bin/arm-linux-gnueabi-{gcc,g++}` — 기본값이 `-march=armv7-a+fp -mfloat-abi=softfp -mfpu=vfpv3-d16`로 rootstrap ELF Flags(`0x5000200`, soft-float ABI)와 일치합니다.
- **툴체인 파일**: `cmake/tizen_armv7l.cmake` — 툴체인에 내장된 sysroot는 읽을 수 없으므로 `--sysroot`를 컴파일·링크 플래그에 명시하고, ABI 플래그를 고정합니다. `TIZEN_SYSROOT`, `TIZEN_GCC_BIN`, `TIZEN_STUDIO_HOME` 환경 변수로 경로를 바꿀 수 있습니다.

### 8.2 부족한 `armv7l` 패키지 빌드 (`agent-cli gbs-run`)
`dali-application`, `dali-ui`, `tizen-action`을 기존 GBS 슬롯에서 `profile.tizen`(reference 저장소)으로 빌드합니다. Wave 0에서 확인한 대로 `--ccache`는 사용하지 않습니다.

```bash
cd ~/samba/agent
agent-cli gbs-run run --repo workspace/dali-application --arch armv7l --profile profile.tizen \
  --log-out "$SCRATCH/gbs-dali-application.log" --task-id <TASK> --slot 2
agent-cli gbs-run run --repo workspace/dali-ui --arch armv7l --profile profile.tizen \
  --log-out "$SCRATCH/gbs-dali-ui.log" --task-id <TASK> --slot 2   # 같은 슬롯에서 의존 순서대로
agent-cli gbs-run run --repo workspace/tizen-action --arch armv7l --profile profile.tizen \
  --log-out "$SCRATCH/gbs-tizen-action.log" --task-id <TASK>
```

- `tizen-action`은 `%check`의 `DefaultEntityKindsTest.CatalogKeepsEntityKindRules` 1건이 `x86_64`와 동일하게 실패하므로 RPM이 생성되지 않습니다. 이 경우 슬롯 `BUILDROOT`의 설치 트리를 `--tree`로 오버레이합니다.
- 슬롯 로컬 저장소에 `*-unittests` RPM이 있으면 `have choice for libaul.so.0` 오류가 날 수 있습니다. 충돌 RPM만 `tmpdir/<Task ID>/held-local-rpms/`로 옮기고 `SHA256SUMS`와 함께 보관한 뒤 빌드 후 그대로 복원합니다(`--clean-repos` 사용 금지).

### 8.3 오버레이 sysroot 조립
```bash
python3 scripts/build_sysroot_overlay.py --arch armv7l \
  --rpm-dir "$STAGE/unified" --rpm-dir "$STAGE/extra" \
  --tree "$TIZEN_ACTION_BUILDROOT" \
  --exclude '^rust' --exclude '^glibc' --exclude '^libstdc' --exclude '^libgcc' \
  --exclude '^gcc' --exclude '^systemd' --exclude '^linux-glibc'
```

- `--arch`는 기본 rootstrap(`x86_64`: `emulator64.core`, `armv7l`: `device.core`)과 출력 위치(`.work/sysroot-<arch>`)를 결정하고, 해당 아키텍처 및 `noarch` RPM만 선택합니다(debug/test 패키지 제외, 같은 패키지의 최신 버전이 마지막에 풀리도록 버전 순 정렬).
- 호스트 빌드 환경 패키지(`glibc`, `libstdc++`, `gcc` 등)는 툴체인·rootstrap과 충돌하므로 `--exclude`로 제외합니다.
- 누락된 `.pc` 의존성(`tizen-core-wl`, `pixman-1`, `app-core-tcore-cpp`, `mount` 등)은 reference RPM 저장소(`~/GBS-RPM`)에서 찾아 `--rpm-dir` 스테이징에 추가합니다.

### 8.4 빌드·테스트·패키징·검증
```bash
cmake -S . -B /path/to/build-armv7l -DCMAKE_TOOLCHAIN_FILE=cmake/tizen_armv7l.cmake \
  -DBUILD_TIZEN_APPS=ON -DBUILD_TESTING=OFF -G Ninja
cmake --build /path/to/build-armv7l -j$(nproc)

# GTest (32개 스위트)는 qemu-user로 실행: 체인루트 glibc/glib + 툴체인 libstdc++ + 오버레이 sysroot
qemu-arm-static -L "$CHROOT" \
  -E LD_LIBRARY_PATH="$TOOLCHAIN_LIB:$CHROOT/usr/lib:$CHROOT/lib:.work/sysroot-armv7l/usr/lib" \
  /path/to/build-tests-armv7l/apps/settings/settings-domain-tests

python3 scripts/package_all.py --build-dir /path/to/build-armv7l --arch armv7l --out-dir dist/armv7l
python3 scripts/verify_artifacts.py --dist-dir dist/armv7l --arch armv7l
python3 -m unittest discover -s scripts/tests -v
```

`verify_artifacts.py`는 ZIP 무결성·서명 파일 3종·모든 ELF의 아키텍처·매니페스트의 구 ID 잔존 여부, `.action`과 패키지의 일치를 확인합니다. 플러그인 `.so`는 `TIZEN_ACTION_EXECUTE`를 export하고 DALi·app-core 계열 라이브러리에 의존하지 않아야 합니다(`readelf` 필요). 하나라도 실패하면 비정상 종료합니다. 결과와 산출물 표는 [ID 전환·`armv7l` 검증 보고서](../verification/armv7l-and-id-rename.md)를 참고하세요.
