import sys
from pathlib import Path

from policy import Policy, command, parse_block


def line() -> str:
    value = sys.stdin.readline()
    if not value:
        raise EOFError
    return value


def read_init() -> str:
    values = [line() for _ in range(4)]
    return next(value.split()[1] for value in values if value.startswith("TEAM"))


def read_round() -> str:
    values = [line() for _ in range(5)]
    message_count = int(values[-1].split()[1])
    values += [line() for _ in range(message_count + 49)]
    body_header = line()
    values.append(body_header)
    values += [line() for _ in range(int(body_header.split()[1]) + 15)]
    return "".join(values)


def main() -> None:
    team = read_init()
    policy = Policy(Path(__file__).with_name("model.json"))
    while True:
        try:
            obs = parse_block(read_round(), team)
        except EOFError:
            return
        action = policy.act(obs)
        print(command(obs, action))
        print(f"INDICATOR RL:{action}")
        print("ENDTURN", flush=True)


if __name__ == "__main__":
    main()
