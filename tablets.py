"""Observe relay output. Local reception and source acquisition are separate clocks."""
import argparse
import json
import os
import socket
import sys
import time

PORTS = {"pfd": 12345, "mfd": 12346}
LIMIT = 16384


def iter_json_from_stream(sock):
    """Parse complete lines only, bounding storage even without a delimiter."""
    with sock.makefile("rb") as stream:
        while True:
            raw = stream.readline(LIMIT + 2)
            if not raw:
                return
            if not raw.endswith(b"\n") or len(raw) > LIMIT + 1:
                raise ValueError("linha incompleta ou excessiva")
            try:
                item = json.loads(raw.decode("utf-8"))
            except (UnicodeError, ValueError, RecursionError) as error:
                raise ValueError("JSON inválido") from error
            if not isinstance(item, dict):
                raise ValueError("objeto esperado")
            yield item


def describe(obj, received_ms, previous, synced=False):
    stamp = obj.get("sample_time_ms")
    if type(stamp) is not int or not 0 < stamp < 2**63:
        raise ValueError("horário de aquisição inválido")
    state = "nova"
    if previous is not None:
        if stamp == previous:
            state = "repetida"
        elif stamp < previous:
            state = "fora_de_ordem"
    age = "não_verificada"
    if synced:
        delta = received_ms - stamp
        age = str(delta) if delta >= 0 else "relógio_futuro"
    return (f"aquisição_ms={stamp} recepção_ms={received_ms} idade_ms={age} estado={state}",
            max(stamp, previous or 0))


def arguments(argv):
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("target", nargs="*", metavar="CANAL ou HOST PORTA")
    cli.add_argument("-v", "--verbose", action="store_true", help="mostrar também o JSON recebido")
    cli.add_argument("--synced", action="store_true", help="relógios UTC verificados externamente")
    options = cli.parse_args(argv)
    if not options.target:
        options.target = ["pfd"]
    if len(options.target) == 1 and options.target[0].lower() in PORTS:
        name = options.target[0].lower()
        options.host = os.getenv("TABLETS_HOST", "127.0.0.1")
        port = os.getenv(name.upper() + "_OUT_PORT", str(PORTS[name]))
    elif len(options.target) == 2:
        options.host, port = options.target
    else:
        cli.error("use pfd, mfd ou HOST PORTA")
    if not options.host or not port.isascii() or not port.isdigit() or len(port) > 5 or not 1 <= int(port) <= 65535:
        cli.error("destino ou porta inválida")
    options.port = int(port)
    return options


def main(argv=None):
    args = arguments(argv)
    try:
        with socket.create_connection((args.host, args.port), timeout=5) as sock:
            sock.settimeout(10)
            last = None
            for item in iter_json_from_stream(sock):
                message, last = describe(item, time.time_ns() // 1_000_000, last, args.synced)
                print(message, flush=True)
                if args.verbose:
                    print(json.dumps(item, ensure_ascii=False), flush=True)
        print("Fluxo encerrado. Dados indisponíveis.", file=sys.stderr)
        return 1
    except (OSError, ValueError) as error:
        print(f"Monitor indisponível: {error}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(main())
