# 팀 기록 vs 개인(`kmj`) 실험 구분 및 복귀용 인덱스

- **원본 팀 저장소:** `https://github.com/AMR-team-14/AMR_Team_14`
- **정리 기준일:** 2026-12-22
- **근거 자료:** `AMR14_final_presentation_v3.21.html` 부록 A3~A5 (39~41쪽), `team_share/experiments/kmj_*` 리포트

---

## 1. GitHub 브랜치별 역할 구분 (`AMR_Team_14`)

| 브랜치 | 담당자 | 수행 내용 | 상태 (팀 발표 12/08 기준) | 본 레포 포함 여부 |
| :--- | :--- | :--- | :--- | :--- |
| `main` | 팀 공통 | 공통 평가기(`score.cjs`, `jsim.cjs`), 대표 답안, Case별 색인, 보고서 웹페이지 | 기준 브랜치 | `simulator/` 포함 |
| `DOE1119 → kmj` | **곽민재 (본인)** | C++20/OpenMP 비트 일치 DES, 교차로 병목 규명, v3~v7 탐색 엔진, Exact-LB `DFS-BnB`, GitHub Actions 12샤드 병렬 파이프라인 | PR 2건 열림 | **전체 정리 포함** (`src/`, `experiments/`, `docs/personal/`) |
| `jsm` | 장승민 | 5Case 공통 실험, 보고서 `d405d08` | `main` 반영 (1커밋 남음) | 팀 최종 발표 HTML로 요약 참조 |
| `jsm-robust-expd` | 장승민 | 실험 D(구조 이식/임계값) 본실험, 넓은 이식 | `main` 반영 | 팀 최종 발표 HTML로 요약 참조 |
| `ml-surrogate-benchmark` | 장승민 | 팀 ML 대리모델 벤치마크 | `main` 반영 | 팀 최종 발표 HTML로 요약 참조 |
| `jinhong-experiments → pjh` | 박진홍 | `jsim.js` 원형 포팅(`cpp/agvx.cpp` 2판), 공통 파이프라인(MIP, C++ 채점기), Case별 탐색 | 개인 기록 보관 | `simulator/internal/jsim.cjs`(출처 명시)만 포함 |
| `pjh-expd-deep-results` | 박진홍 | 실험 D 깊은 판 (구조 4 × Case 5) | PR 1건 열림 | 미포함 (원본 팀 저장소 참조) |
| `kyudam-experiment → jkd` | 전규담 | 개인 원본 → 정리본 | 개인 기록 보관 | 미포함 (원본 팀 저장소 참조) |
| `younbean → yb` | 윤빈 | 개인 원본 → 정리본 (C4 방향, 리프 실험) | 개인 기록 보관 | 미포함 (원본 팀 저장소 참조) |

---

## 2. 본인(`kmj`) 실험 버전 계보 (복귀 후 빠른 회상용)

| 단계 | 소스 / 리포트 | 핵심 내용 | 대표 결과 |
| :--- | :--- | :--- | :--- |
| **기반 구축** | `src/common/jsim_exact.hpp` | `simulator/score.cjs` + `jsim.cjs` 비트 일치 C++20/OpenMP 포팅 | 초당 954~1,207회, 오차 `0.0000` |
| **V3 (강건 탐색)** | `src/core/alternating_flow_beam_sa.cpp`<br>`docs/personal/v3_robust_report.md` | 이중 유량(`f_AVG`×`f_URG`), 0-좀비 노드 제거(`w==0 ⇒ qo==1`), 원거리 `urg,min`, 1,005시드 + `CVaR20` | `1..500`: `4,342.19pt` (v2 대비 `-27.93pt`)<br>OOS `3001..3500`: `4,342.64pt` |
| **V4 (구조 이식)** | `AMR_Insight_Portfolio_Report.md` 부록 | `w`-루트 골격 고정 + 임계값 40회 보정으로 타 맵 이식 | 무보정 대비 `-10.1% ~ -28.4%` |
| **V5 → V6 (OCBA + Macro-LNS)** | `src/core/ocba_ils_beam_v6.cpp`<br>`docs/personal/v6_macro_lns_report.md` | 깊이 1~3 무가지치기 다양성 + 2-Ply 동시 확장 + Macro-LNS + 통합 대수 OCBA | `1..500`: **`4,341.59pt`**, OOS `5001..5500`: **`4,342.49pt`**, OCBA 예산 **54.4~54.7% 절감** |
| **비용 교환비 확장** | `experiments/kmj_scripts/exp_cost_ratio_dir_11_15.cpp`<br>`docs/personal/cost_ratio_dir_report.md` | `f_avg / min_f_avg` 4개 대역(`≤1.05`, `1.05~1.20`, `1.20~1.40`, `>1.40`) 재탐색 | C2·C4·C5 전역 최적이 **Band 1(`1.05~1.20`)**에 위치 (`>1.20` 전 케이스 악화) |
| **Exact-LB `DFS-BnB`** | `src/core/dfs_bnb_solo.cpp`<br>`.github/workflows/kmj-dfs-overnight.yml` | 순서통계량 기반 오차 0% 점진 하한 `LB^(k)` + 12샤드 GitHub Actions 병렬 탐색 | 완성 리프 `31,066`개 중 `21,723`개 조기 중단 (C2 `99.87%`, C5 `99.93%`), `11..15` 총합 **`4,310.0033pt`** |
| **V7 (ML for OR)** | `src/core/export_dir_dataset.cpp`<br>`src/ml/train_ranker.py`<br>`docs/personal/v7_ml_dir_ranker_report.md` | 12개 그래프 피처(`X`) → 30시드 비용(`Y`) GBDT 회귀 (5-Fold OOS) | Recall@10%: C2 **`15%→95%`**(`ρ=0.8826`), C5 **`10%→75%`**(`ρ=0.9531`) |

---

## 3. 시드 사용 지도 (팀 발표 부록 A3, 39쪽 기준)

| 용도 | 시드 범위 | 비고 |
| :--- | :--- | :--- |
| 공개 확인 (leaderboard) | `11~15` | C2~C5 과제 채점, `1~500`에 포함 |
| V3 강건 검증 | `1~500` / `3001~3500` | `1..500` 선발 및 독립 OOS |
| V6 강건 검증 / 보류 검증 | `1~500` / `5001~5500` | `5001..5500`은 탐색 미사용 |
| 팀 최종 실험 D 본실험 최종 | `3,000,001~3,000,500` | 탐색과 완전 분리 |

---

## 4. 팀 최종 통합 수치 vs 본인(`kmj`) 최종 수치 대조

| Case | 기준선 (`11..15`, 팀 발표 A4) | 본인 `kmj` 공개 (`11..15`, `submission_csv/`) | 본인 `kmj` 강건 (`1..500`, `robust_v6_ans/`) | 팀 통합 공개 (`11..15`, A4) | 팀 통합 강건 (`1..500`, A4) |
| :---: | :---: | :---: | :---: | :---: | :---: |
| **C1** | `1,248.42` | `1,174.6352` | `1,183.7044` | `1,170.20` | `1,180.56` |
| **C2** | `1,251.90` | `613.2799` | `616.6694` | `613.16` | `603.48` |
| **C3** | `1,453.01` | `962.2805` | `974.5400` | `962.28` | `974.54` |
| **C4** | `1,513.20` | `788.9493` | `791.5305` | `788.95` | `790.42` |
| **C5** | `957.15` | `770.8584` | `775.1491` | `770.82` | `774.78` |

*(C1~C5 `robust 1~500` 수치는 시드별 평균이 아니라 픽업 기록을 합친 Pooled 비용 기준. 팀 통합 C2 `603.48` 등의 개별 출처 브랜치는 원본 `AMR_Team_14` `main` 기준 `[확인 필요]`.)*
