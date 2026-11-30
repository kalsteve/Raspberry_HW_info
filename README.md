# Raspberry HW Info

라즈베리파이의 보드 정보와 CPU, 메모리, 디스크, 네트워크 상태를 수집하는 Linux용 C 프로그램입니다. 약 1초마다 지표를 갱신하며 TCP 요청에 최근에 수집한 값을 JSON으로 응답합니다.

## 설치 및 실행

Raspberry Pi OS 및 Debian 계열에서 빌드 도구와 json-c 개발 패키지를 설치합니다.

```sh
sudo apt update
sudo apt install build-essential libjson-c-dev
make
./hwmoniter
```

네트워크 인터페이스의 기본값은 `eth0`입니다. `ip -br link`로 인터페이스 이름을 확인하고, Wi-Fi를 모니터링하려면 해당 이름을 인수로 넘깁니다.

```sh
./hwmoniter wlan0
```

서버는 IPv4의 모든 인터페이스에서 TCP 포트 `9892`를 엽니다. 프로토콜에는 인증과 암호화가 없으며 응답에 보드 시리얼 번호가 포함될 수 있습니다. `Ctrl+C`로 종료합니다.

## TCP 요청과 응답

클라이언트가 데이터를 보내면 서버가 JSON 객체 하나와 종료 바이트 `0x00`을 반환합니다. 서버는 연결을 한 번에 하나씩 처리하며 요청 문자열의 내용은 해석하지 않습니다. TCP는 메시지 경계를 보존하지 않으므로 예제처럼 짧은 요청을 보내고 응답의 종료 바이트까지 읽은 뒤 다음 요청을 보내세요.

```sh
python3 - <<'PY'
import json
import socket

with socket.create_connection(("127.0.0.1", 9892), timeout=3) as client:
    client.sendall(b"status")
    payload = bytearray()
    while not payload.endswith(b"\0"):
        chunk = client.recv(4096)
        if not chunk:
            raise EOFError("JSON 응답이 끝나기 전에 연결이 닫혔습니다.")
        payload.extend(chunk)
    print(json.dumps(json.loads(payload[:-1]), indent=2, ensure_ascii=False))
PY
```

| 필드 | 의미 및 단위 |
| --- | --- |
| `BOARD_INFO` | 모델, 하드웨어, 리비전, 시리얼 번호, Linux 버전. 읽을 수 없는 항목은 빈 문자열입니다. |
| `CPU_INFO` | `CPU_ID`가 `0`인 항목은 전체 CPU, 나머지는 Linux CPU 번호에 1을 더한 값입니다. `usage`는 %, `clock`은 kHz, `temp`는 °C입니다. 온도는 보드의 공통 측정값이며, 전체 CPU의 클럭과 읽을 수 없는 클럭·온도는 0입니다. |
| `DISK_INFO` | 마운트된 `/dev/` 장치의 목록입니다. 용량은 KiB, 사용률은 %입니다. 여유 공간은 일반 사용자에게 사용 가능한 공간을 기준으로 합니다. |
| `RAM_INFO` | 용량은 KiB, 사용률은 %입니다. `used`는 전체 메모리에서 `MemAvailable`을 뺀 값이며, `free`는 `MemFree`입니다. |
| `NETWORK_INFO` | 지정한 인터페이스의 송수신 속도를 바이트/초로 표시합니다. `receive_percent`, `transmit_percent`는 직전 속도 대비 현재 속도의 비율이며 직전 속도와 같으면 100입니다. |

기존 응답과 호환되도록 숫자 지표는 JSON 문자열로 반환합니다. 첫 샘플에서 CPU 사용률과 네트워크 속도는 0입니다. 지정한 인터페이스가 없으면 네트워크 값은 0입니다.

## 코드 구조

| 파일 | 역할 |
| --- | --- |
| `main.c` | 실행 인수와 종료 상태 처리 |
| `hwmoniter.c`, `hwmoniter.h` | Linux `/proc`, `/sys` 및 마운트 정보에서 지표 수집 |
| `toJson.c`, `toJson.h` | 기존 JSON 응답 형식으로 변환 |
| `socket_server.c`, `socket_server.h` | 주기적 지표 갱신, TCP 연결 및 응답 처리 |
| `tests/metrics.c` | 하드웨어 지표 수집과 JSON 직렬화 확인 |
| `tests/smoke.py` | JSON 응답과 같은 연결에서의 반복 요청, 재접속 확인 |

네트워크 소켓 없이 수집과 직렬화만 확인하려면 `make check-metrics`를 실행합니다. Python 3가 설치된 환경에서 `make check`로 통합 검사를 실행합니다. 검사 전에 TCP 포트 `9892`를 비워 두세요. `make clean`으로 빌드 결과물을 제거합니다.
