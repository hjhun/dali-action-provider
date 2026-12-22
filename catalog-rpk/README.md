# `catalog-rpk` — `#366301` 기본 액션 카탈로그 RPK 패키징

이 디렉터리는 `tizen-action` 커밋 `00a7f38` (`#366301` 백업 카탈로그)의 `default-actions/` 스키마(`entities/*.entity`, `categories/*.category`, `actions/*.action`, `action.seq`)를 재현 가능하고 플랫폼 서명된 Tizen RPK로 패키징하기 위한 템플릿과 안내를 담고 있습니다.

## 빌드 및 설치 방법

```bash
# 값은 환경에 맞게 바꿉니다. ACTION_CATALOG_DIR의 기본값은
# ~/samba/agent/workspace/tizen-action/default-actions 입니다.
export ACTION_CATALOG_DIR=/path/to/tizen-action/default-actions
OUT=/path/to/output
SCRATCH=/path/to/scratch

python3 scripts/package_catalog_rpk.py \
  --output "$OUT/org.tizen.action-catalog.rpk" \
  --scratch-dir "$SCRATCH"

python3 scripts/verify_ornn.py install "$OUT/org.tizen.action-catalog.rpk"
```

- 기본 패키지 ID: `org.tizen.action-catalog`
- 기본 버전: `1.13.2` (`res-version="2.0.0"`)
- 서명 프로파일: `action-provider-test-platform`
- 참고: `default-actions/plugin-actions/`는 `default-actions/CMakeLists.txt`와 동일하게 RPK에 글로빙하지 않으며, 각 TPK/RPK 프로바이더가 자신의 `.action` 메타데이터로 등록합니다.
