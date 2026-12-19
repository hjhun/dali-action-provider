# DALi One UI Action Provider Suite

`tizen-action`(`#366301`, `00a7f38`) 최신 카탈로그 기반의 **100% C++ Samsung One UI DALi 액션 프로바이더 스위트**입니다.

## 구성 요약 (총 25개 패키지)

- **공통 라이브러리 (`shared/`)**:
  - `oneui-dali`: Samsung One UI 6/7 디자인 토큰, 반응형 브레이크포인트(`Compact`/`Medium`/`Expanded`), 공통 컴포넌트(`OneUiScaffold`, `OneUiCard`, `OneUiListItem`, `OneUiSearchBar`, `OneUiEmptyState`)
  - `action-common`: `OneUiAppBase`(`DaliApplication` 상속), `Common_View` 3종 자동 레지스트리, SQLite WAL `StateStore` 및 `inotify` 변경 감지기
  - `service-common`: `ServiceAppBase`(`service_app_main` C++ 래퍼), Option A `rpc-port` 플러그인 브리지 서버(`PluginBridgeServer`)
  - `plugin-common`: 플러그인 `.so` C ABI 래퍼, Option A `rpc-port` 플러그인 브리지 클라이언트(`ForwardPluginAction`)
- **카탈로그 RPK (`catalog-rpk/`)**: `#366301` `default-actions/` 스키마를 재현 가능한 플랫폼 서명 RPK로 패키징 (`scripts/package_catalog_rpk.py`)
- **앱 TPK (`apps/`, 22개)**:
  - Dual-TPK (`<ui-application>` + `<service-application>`): 17개 (`settings`, `calendar`, `reminder`, `photo`, `health`, `music`, `video`, `broadcast`, `art`, `camera`, `iot`, `gaming`, `multiview`, `browser`, `system`, `appaccount`, `profile`)
  - UI 전용 TPK: 4개 (`screenshare`, `home`, `presentation`, `securitycenter`)
  - Service 전용 TPK: 1개 (`context`)
- **플러그인 전용 RPK (`plugins/`, 3개)**: `app` (`Tizen.Action.App` 11), `control` (`Tizen.Action.Control` 2), `screen` (`Tizen.Action.Screen` 1)

## 빌드 및 검증 명령

```bash
# 1. 카탈로그 RPK 패키징
python3 scripts/package_catalog_rpk.py --output /path/to/default-actions-catalog.rpk

# 2. x86_64 오버레이 rootstrap 기반 슈퍼빌드 (-std=c++17 -Wall -Wextra -Werror)
cmake -S . -B /path/to/build-x86_64 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/tizen_x86_64.cmake \
  -G Ninja
cmake --build /path/to/build-x86_64 -j$(nproc)

# 3. tizen-ornn 설치 및 검증
python3 scripts/verify_ornn.py install /path/to/<pkg>.tpk
```

## Wave별 검증 보고서

- [Wave 0 검증 보고서](verification/wave0.md)
- [Wave 1 검증 보고서](verification/wave1.md)
