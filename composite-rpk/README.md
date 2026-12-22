# Composite Actions Overlay RPK (`composite-actions`)

`dali-action-provider`의 네이티브 액션(Plugin / AppControl)을 조합하는
Composite Action 오버레이 리소스 패키지(`type="rpk"`,
`res-type="org.tizen.action.composite-overlay"`)입니다.

## 포함된 샘플 (3종)

1. `actions/Tv_Tizen.Action.Composite_GetAudioAndZoomStatus.action`
   - **유형:** `read` · 크로스 도메인 다단계 조회 (`System` BT/Wi-Fi 볼륨 + `Settings` 확대 비율)
2. `actions/Tv_Tizen.Action.Composite_OpenNamedPhonePhotos.action`
   - **유형:** `execute` (`requiresConfirmation: true`) · 조회 → `select(casefold)` → 실행 (`Photo` Storage Share)
3. `actions/Tv_Tizen.Action.Composite_ApplyZoomWhenEnabled.action`
   - **유형:** `write` (`requiresConfirmation: true`) · `when` 조건 분기 + Plugin/AppControl 하이브리드 (`Settings` 확대 비율 조건부 변경)

## 패키징 및 검증

```bash
# 1. 플랫폼 서명 Composite 오버레이 RPK 생성
python3 scripts/package_composite_rpk.py --output dist/x86_64/composite-actions.rpk

# 2. 에뮬레이터 설치 및 실기 검증
sdb -s <serial> install dist/x86_64/composite-actions.rpk
python3 scripts/verify_composite.py --serial <serial>
```

상세한 스키마 작성법과 실행 결과는 [docs/composite-actions-guide.md](../docs/composite-actions-guide.md)를 참고하세요.
