# 로컬 보관 아카이브 목록 (Git 미포함)

공개 저장소 위생 및 개인정보 보호를 위해 아래 항목은 로컬 `c:\logistic_final_project_AGV\`에만 보관하고 GitHub(`kwak-kwak-2/new_version`)에 업로드하지 않았습니다.

- **`bin/*.exe` (10개):** `scripts/build.ps1` 또는 `CMakeLists.txt`로 재빌드 가능한 컴파일 산출물
- **`logs/*.log` (3개):** 실행 원시 로그 (`optimization_v3_robust.log`, `leaderboard_11_15_*.log`)
- **`data/c1.json`:** `simulator/spec/c1.json`(3,204B)과 `-426B` 차이가 있어 `+2.2pt` 오차를 유발하던 구버전 파일 → 공식 스펙(`simulator/spec/c1~c5.json`)으로 단일화
- **`_archive/old_presentations/`:** 구버전 발표자료 (`v12`, `v20`, `v3.16`, 팀공유패키지 zip, `AMR_DIspatching_report.pptx`)
- **`_archive/old_portfolio_drafts/`:** 임시 단일 페이지 초안 (`portfolio_page3_simulator.html`, `.pdf`)
- **`[PS인턴]_곽민재_CV.pdf`, `[PS 인턴]_곽민재_포트폴리오.pdf`:** 전화번호·이메일 등 개인정보 포함으로 제외
- **`team_share/legacy/`:** 초기 구버전 `agv_solver.cpp` 및 중복 CSV/JSON/리포트
