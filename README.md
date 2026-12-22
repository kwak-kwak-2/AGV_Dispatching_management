# AGV/OHT 통로 방향 · 차량 대수 · 배차 규칙 공동 최적화

> **교차로 0.36분 고정 점유 병목을 규명하고, C++20 이산사건 시뮬레이터 · 이중 유량 선별 · 배차 트리 · 분기한정법(DFS-BnB) · GBDT 방향 선별기를 결합해 AGV 운영 총비용을 최소화한 프로젝트**  
> **Tech Stack:** `C++20`, `OpenMP`, `Python (scikit-learn)`, `Node.js (Reference Evaluator)`, `GitHub Actions`  
> **Origin:** 팀 저장소 [`AMR-team-14/AMR_Team_14`](https://github.com/AMR-team-14/AMR_Team_14) (`kmj` 브랜치 개인 실험 + `main` 팀 공통 결과 정리본)  
> **역할·브랜치 구분 & 복귀용 인덱스:** [`docs/team_final/OWNERSHIP_AND_BRANCH_MAP.md`](docs/team_final/OWNERSHIP_AND_BRANCH_MAP.md)

---

## 1. Key Results (검증된 실측 수치)

| 검증 항목 | 기준 (Baseline) | 결과 | 비고 / 출처 |
| :--- | :--- | :--- | :--- |
| **교차로 병목 규명** (`0.36분` 제거 What-if) | 전체 교차로 비용 | **고정 점유 비중 58.4%~86.3%** (C2 84.9%, C4 86.3%, C5 86.0%) | [`AMR_Insight_Portfolio_Report.md`](docs/personal/AMR_Insight_Portfolio_Report.md) |
| **통로 방향 선별** (이중 유량) | 기준 방향 (`z0`) | **C2 -31.3%, C5 -11.2%, C4 -4.6%** (C3 변화 없음: 반례) | `f_avg/min_f_avg ∈ (1.00, 1.20]` |
| **배차 규칙 단독** (`de,max` 편승 회송) | 동일 트리 내 노드 제거 | **전 케이스 -2.5%~-18.6%** (C2 `761.87→620.19`) | 사전 빈 차 이동은 **+8%~+27% 악화**로 제외 |
| **고전 규칙 대비** (동일 `optDir`, 500시드) | STTF (`de,min`) `4,680.44pt` | **최종 트리 `4,341.59pt` (`-338.84pt`, `-7.24%`)** | 초기 `FIFO` `6,965.21pt` 대비 **-37.7%**, `DQ=0` |
| **강건성(V6) 최종** (`1..500` / OOS `5001..5500`) | V3 `4,342.19pt` / V5 `4,351.31pt` | **`4,341.59pt` / OOS `4,342.49pt`** (`DQ = 0 / 500`) | `score.cjs --trace` 일치, OCBA 예산 **54.4~54.7% 절감** |
| **Exact-LB `DFS-BnB`** (`11..15`) | 31,066개 완성 리프 | **21,723개 오차 0% 조기 중단** (C2 **99.87%**, C5 **99.93%**) | `leaderboard_11_15/` 총합 **`4,310.0033pt`** |
| **GBDT 방향 선별기** (5-Fold OOS) | 정적 `sum_fd` Recall@10% | **C2 `15%→95%` (`ρ=0.8826`), C5 `10%→75%` (`ρ=0.9531`)** | C2 1,600샘플 / C5 324전수, 상위 20% 내 C2 Top-20 100% |
| **시뮬레이션 처리량** | Node.js 기준 엔진 | **C++20/OpenMP `954~1,207회/초`** | `jsim_exact.hpp` vs `score.cjs` 오차 `0.0000` |

*(팀 최종 통합 `robust 1~500` 수치: `C1 1,180.56 / C2 603.48 / C3 974.54 / C4 790.42 / C5 774.78` — 출처: [`AMR14_final_presentation_v3.21.html`](docs/team_final/AMR14_final_presentation_v3.21.html) 부록 40쪽. 개인 `kmj` 최종과 구분 기재.)*

---

## 2. Problem Formulation (문제 정의 및 제약조건)

- **의사결정 변수:** 통로 방향 $x_e \in \{0,1\}$, 투입 차량 대수 $n \in \mathbb{Z}^+$, 배차 의사결정 트리 $\mathcal{T}$ (노드 $\le 9$, 변수 5종: `urg, w, de, dl, qo`)
- **목적함수:**
  $$\min_{x,\,n,\,\mathcal{T}}\; C = 15n + 0.6\lambda\bar{W} + 100U_{95}$$
  ($n$: 차량 대수, $\lambda$: 시간당 주문 도착률, $\bar{W}$: 평균 픽업 대기시간, $U_{95}$: 긴급 주문 대기 95퍼센타일)
- **하드 제약조건:**
  - 방향 지정 후 전체 주행망 강연결 ($\text{SCC}(x)=1$); Case 1은 `fixedDir` 고정, Case 5는 브리지 평행 차선 동시 반전
  - 모의 운행 3,000분(워밍업 300분), 실행 중 대기열 $\le 300$, 종료 잔여 대기열 $\le 30$ (초과 시 반려/`DQ`)
  - 트리 노드 1~9개, 루트 1, 경로 내 동일 변수 중복 금지, `urg` 임계값 `0.5`
- **물리 상수 (`FAC = 60 / at = 1.2`):** 공차 주행 `0.020분/m` (`ve=60`), 적재 주행 `0.024분/m` (`vc=50`), 상·하차 각 `0.6분`, 3차로+ 교차로 상호배제 점유 `0.36분` (`p=0.3`)

---

## 3. Methodology & Trade-offs

1. **C++20/OpenMP 이산사건 시뮬레이터 (`src/common/jsim_exact.hpp`):** Python GIL 및 Node.js 반복 연산 한계를 극복하기 위해 팀 기준 평가기(`simulator/internal/jsim.cjs`)의 Mulberry32 난수·사건 순서를 비트 일치 포팅.
2. **이중 유량 통로 선별 (`f_AVG` × `f_URG`):** 단순 `sum_fd` 최소화는 긴급 복귀 경로 단절로 `+6.7%` (`+51.6pt`) 악화. Floyd-Warshall + SPFA MCMF + M/D/1 교차로 대기 근사로 후보를 압축하고, $f_{\text{AVG}} \le (1+\delta)\min f_{\text{AVG}}$ ($\delta \in [0.05, 0.20]$) 제약에서 $f_{\text{URG}}$가 낮은 후보(최대 76개)를 시뮬레이터로 2차 검증.
3. **배차 트리 최적화 (`de,max` 편승 회송 + `urg,min` 적체 유예):** 사전 빈 차 이동은 교차로 통행 2배(`+8~27%` 악화)로 제외. `w==0 ⇒ qo==1` 불변식(37.7만 건 로그 검증)으로 좀비 노드를 제거하고, 깊이 1~3 평탄 지형 때문에 2-Ply 동시 확장·Macro-LNS·OCBA(V6)와 순서통계량 Exact-LB `DFS-BnB`를 결합.
4. **확장 제안 — GBDT 방향 선별기 (`src/ml/train_ranker.py`):** 트리 점수 예측 ML은 리프 상전이로 실패(Top-10 `0/10`)했으나, 방향 비용은 그래프 물리량에 매끄럽게 비례해 12개 피처 기반 `HistGradientBoostingRegressor`(MSE, 5-Fold OOS)로 시뮬레이션 대상 80~90% 사전 제거 가능성을 검증.

---

## 4. Repository Structure

```text
.
├── src/
│   ├── common/            # 공용 코어 헤더 (jsim_exact.hpp, graph.hpp, simulator.hpp 등)
│   ├── core/              # 주력 최적화 엔진 (v3 SA, v6 OCBA/LNS, DFS-BnB, 데이터 추출)
│   └── ml/                # GBDT 방향 선별기 (train_ranker.py)
├── experiments/
│   ├── kmj_scripts/       # 본인 단일 목적 실험 C++ 소스
│   └── kmj_results/       # 강건해(robust_v6_ans), 공개 최종(leaderboard_11_15), ML 데이터셋
├── simulator/             # 팀 공통 기준 Node.js 평가기 및 공식 스펙 JSON (c1~c5)
├── data/sample/           # 공식 스펙 샘플 데이터 (SSOT)
├── scripts/build.ps1      # Windows C++20/OpenMP 빌드 스크립트
├── tests/verify_results.ps1 # 공식 평가기 일괄 검증 스크립트
├── docs/
│   ├── personal/          # 본인 분석·실험 리포트 (기각 가설 포함)
│   └── team_final/        # 팀 통합 최종 발표 HTML (v3.21) 및 브랜치/기여도 인덱스
├── CMakeLists.txt         # 크로스플랫폼 빌드 설정
└── requirements.txt       # Python ML 재현 패키지
```

---

## 5. Quick Start (재현 방법)

```bash
# 1. 클론
git clone https://github.com/kwak-kwak-2/new_version.git
cd new_version

# 2. C++20 + OpenMP 빌드 (Windows PowerShell)
.\scripts\build.ps1

# 3. Node.js 기준 평가기 검증 (Case 1~5)
.\tests\verify_results.ps1 -Set robust -FirstSeed 1 -Count 500
# 또는 단일 케이스
node simulator/score.cjs 1 experiments/kmj_results/robust_v6_ans/ans_c1.csv 1 500 --trace

# 4. GBDT 방향 선별기 5-Fold 교차검증 재현
pip install -r requirements.txt
python src/ml/train_ranker.py
```

---

## 6. Limitations & Future Work

- **비용 계수 비실측:** 목적함수 계수(`15, 0.6, 100`)는 과제 고정 가중치이며 실제 운영 단가가 아님.
- **꼬리 변동성 잔존:** Case 2(격자형)는 500시드 중 **5.8%**에서 $U_{95}$가 2분 이상 폭주. 분산·최대 대기·정체 빈도 지표 추가 필요.
- **현업자 인터뷰(SK AX 성지욱) 피드백:** ① 비용보다 **운영 안정성**(전도·고장·배터리·구역 제어) 우선, ② 제한시간(Hard Deadline) 공정은 벌점이 아닌 **경성 제약**으로 모델링 필요.
- **ML 선별기 범위:** `v7_ml_dir_ranker`는 Case 2(1,600샘플)·Case 5(324전수) 고정 대수·트리 기준 검증이며, $2^{62}$ 규모(Case 4) 전수 추론 및 공동 최적화 전이는 미검증.

---

## 7. Ownership: Team vs My Role (`kmj`)

- **My Role (곽민재, `kmj` 브랜치):** C++20/OpenMP 비트 일치 시뮬레이터(`jsim_exact.hpp`), 교차로 `0.36분` 고정 점유 병목 규명 및 기각 가설 실험, 이중 유량 방향 선별기, v3/v6 강건 탐색(`alternating_flow_beam_sa.cpp`, `ocba_ils_beam_v6.cpp`), Exact-LB `DFS-BnB`, v7 GBDT 방향 선별기, GitHub Actions 12샤드 병렬 파이프라인.
- **Team Contributions (`AMR_Team_14` 기준):**
  - `main`: 공통 평가기(`score.cjs`, `jsim.cjs`) 및 스펙 관리
  - `jsm` (장승민): 5Case 공통 실험, 실험 D 본실험, ML 대리모델 벤치마크
  - `pjh` (박진홍): `jsim.js` 원형 포팅, 공통 파이프라인(MIP/C++), 실험 D 깊은 판
  - `jkd` (전규담) / `yb` (윤빈): Case별 탐색 및 리프/방향 실험
- 상세 대조표: [`docs/team_final/OWNERSHIP_AND_BRANCH_MAP.md`](docs/team_final/OWNERSHIP_AND_BRANCH_MAP.md)
