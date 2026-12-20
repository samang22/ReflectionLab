---
name: ue-mcp-workflow
description: ReflectionLab의 UE MCP 연결 확인, 실행 중인 에디터 식별, 도구 탐색 또는 호출 실패 복구에 사용한다.
---

# 안전한 에디터 연결

저장소 루트를 기준으로 작업한다.

1. 저장소의 .codex/config.toml에서 서버 주소를 확인한다. tools/list 결과에 공통 항목만 있으면 list_toolsets와 describe_toolsets 또는 describe_tools로 호출 형식을 확인한다.
2. call_tool로 읽기 전용 조회를 수행한다. 필요하면 execute_python에서 unreal.Paths.convert_relative_path_to_full(unreal.Paths.get_project_file_path())와 unreal.SystemLibrary.get_engine_version()을 확인한다.
3. 다른 작업본이면 편집하지 않는다. Busy로 미실행이 확실할 때만 완료 후 재시도한다. 타임아웃이면 계획 상태와 실제 값을 먼저 읽어 중복 실행을 피한다.
4. 프로젝트 절대 경로, 버전, 요청에 필요한 도구와 읽기 결과를 확인한다. 실패 시 연결·등록·입력 오류를 구분하고 Docs/AssetAutomation.md에서 등록 조건을 확인한다.
