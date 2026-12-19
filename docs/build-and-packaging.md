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
- **툴체인 파일**: `cmake/tizen_x86_64.cmake`

---

## 2. `actionc` C++ 코드 생성

모든 TIDL 인터페이스(`gen/Impl*.{h,cc}`, `gen/ImplView.{h,cc}`)는 `actionc`로 자동 생성되며 수동 편집을 금지합니다.

```bash
python3 scripts/gen_actions.py
```

CMake 빌드 연동은 `cmake/ActionCodegen.cmake`에 정의되어 있습니다.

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
`BUILD_TESTING=ON`, `BUILD_TIZEN_APPS=OFF`로 구성하면 공통 라이브러리 5개 스위트(`action-common-worker-tests` 포함) + 22개 앱 도메인 + 3개 독립 플러그인(**총 30개 스위트, 77개 테스트**)을 빠르게 빌드·실행할 수 있습니다.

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
LIBPATH="$HOSTRT/usr/lib64:$SYSROOT/usr/lib64:$SYSROOT/lib64"
for bin in $(find /path/to/build-tests -maxdepth 3 -type f -executable -name "*-tests" | sort); do
  "$LD" --library-path "$LIBPATH" "$bin"
done
```

- 데스 테스트는 `fast` 스타일을 사용합니다. `threadsafe` 스타일은 sysroot 로더 없이 재실행되어 라이브러리를 찾지 못합니다.

---

## 4. 3단계 서명 프로파일

`~/tizen-studio-data/profile/profiles.xml`에 구성된 테스트 서명 프로파일을 패키지 최고 권한 레벨에 따라 자동 또는 명시적으로 매핑합니다. 비밀 정보(키스토어 비밀번호 등)는 출력하거나 저장소에 커밋하지 않습니다.

| 프로파일 | 대표 권한 예시 | 대상 |
| :--- | :--- | :--- |
| `action-provider-test-public` | 일반 권한 | 공개 API 전용 패키지 |
| `action-provider-test-partner` | `appmanager.launch`, `datasharing`, `bluetooth.admin` | 파트너 권한 패키지 |
| `action-provider-test-platform` | `appmanager.kill`, `packagemanager.admin`, `volume.set`, `display`, `systemsettings.admin` | 플랫폼 권한 및 검증 스위트 통합 서명 |

---

## 5. 패키징 (TPK · Plugin RPK · Catalog RPK)

### 5.1 카탈로그 RPK
```bash
python3 scripts/package_catalog_rpk.py \
  --output /path/to/default-actions-catalog.rpk
```

### 5.2 앱 TPK (`scripts/package_tpk.py`)
실행 파일은 `bin/`, 플러그인 `.so`는 `lib/`, 액션 스키마는 `res/`에 중복 없이 스테이징한 뒤 `native-signing`으로 서명하고 ZIP 무결성을 검증합니다.

```bash
python3 scripts/package_tpk.py \
  --manifest "$BUILD/apps/system/tizen-manifest.xml" \
  --bin "$BUILD/apps/system/dali-system-ui" \
  --bin "$BUILD/apps/system/dali-system-service" \
  --lib "$BUILD/apps/system/libbt-volume-plugin-action.so" \
  --lib "$BUILD/apps/system/libnetworkspeaker-plugin-actions.so" \
  --res-dir apps/system/res \
  --output "$OUT/org.tizen.dali.system.tpk" \
  --profile action-provider-test-platform \
  --scratch-dir "$SCRATCH"
```

### 5.3 독립 Plugin RPK (`scripts/package_rpk.py`)
```bash
python3 scripts/package_rpk.py \
  --manifest "$BUILD/plugins/app/tizen-manifest.xml" \
  --lib "$BUILD/plugins/app/libplugin-action-tv-app.so" \
  --res-dir plugins/app/res \
  --output "$OUT/org.tizen.dali.plugin.app.rpk" \
  --profile action-provider-test-platform \
  --scratch-dir "$SCRATCH"
```

---

## 6. `tizen-ornn` 설치 및 실기 검증 절차

1. **설치**:
   ```bash
   sdb -s 127.0.0.1:44097 install "$OUT/<pkgid>.tpk"
   sdb -s 127.0.0.1:44097 shell "pkgcmd -l | grep org.tizen.dali"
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
  --app org.tizen.dali.settings \
  --expect ui_created,ui_nav_selected,state_write_ok

# 부정/장애 주입(negative) 검증 (action_err:err 발행 + 크래시 0건)
python3 scripts/verify_dlog.py /path/to/settings_neg_dlog.txt \
  --app org.tizen.dali.settings \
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
