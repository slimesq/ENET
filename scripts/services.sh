#!/usr/bin/env bash
set -euo pipefail

usage() {
    cat <<'EOF'
Usage: services.sh start|stop|status [all|load|login|signal|rtmp] [options]

  --config FILE     Server configuration (default: config/servers.conf)
  --bin-dir DIR     Built executables (default: build/ninja-debug/bin,
                    then build/make-debug/bin or build/ninja-release/bin)
  --state-dir DIR   PID records and logs (default: build/service-runtime)

The target defaults to all. Config and executable paths apply to start.
Only processes started by this script in the selected state directory are managed.
EOF
}

die() {
    printf '%s\n' "$*" >&2
    exit 1
}

if [[ ${1:-} == --help || ${1:-} == -h ]]; then
    usage
    exit 0
fi

action=${1:-}
case "$action" in
    start|stop|status) shift ;;
    *) usage >&2; exit 2 ;;
esac

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
config="$root/config/servers.conf"
bin_dir=''
state_dir="$root/build/service-runtime"
target=''
while (( $# )); do
    case "$1" in
        --config|--bin-dir|--state-dir)
            (( $# >= 2 )) && [[ -n $2 ]] || die "Missing value for $1"
            case "$1" in
                --config) config=$2 ;;
                --bin-dir) bin_dir=$2 ;;
                --state-dir) state_dir=$2 ;;
            esac
            shift 2
            ;;
        all|load|login|signal|rtmp)
            [[ -z $target ]] || die 'Specify one target.'
            target=$1
            shift
            ;;
        --help|-h) usage; exit 0 ;;
        *) die "Unknown argument: $1" ;;
    esac
done

declare -A programs=(
    [load]=LoadBanceSvr [login]=LoginSvr [signal]=SigSvr [rtmp]=RtmpSvr
)
case "${target:-all}" in
    all)
        if [[ $action == stop ]]; then
            services=(rtmp signal login load)
        else
            services=(load login signal rtmp)
        fi
        ;;
    *) services=("$target") ;;
esac

# Linux records the process start time in field 22. Strip the name first,
# since that field may contain spaces and parentheses.
process_start_time() {
    local pid=$1 stat
    local -a fields
    [[ $pid =~ ^[1-9][0-9]*$ && $pid != 1 ]] || return 1
    if ! IFS= read -r stat 2>/dev/null < "/proc/$pid/stat"; then
        return 1
    fi
    read -ra fields <<< "${stat##*) }"
    [[ ${fields[0]:-} != Z && ${fields[0]:-} != X &&
        ${fields[19]:-} =~ ^[0-9]+$ ]] || return 1
    printf '%s\n' "${fields[19]}"
}

owns_process() {
    local pid=$1 start_time=$2 program=$3 actual_start actual_program
    actual_start=$(process_start_time "$pid") || return 1
    [[ $start_time == "$actual_start" ]] || return 1
    actual_program=$(readlink -- "/proc/$pid/exe" 2>/dev/null) || return 1
    # A rebuild may replace the executable while the old process is running.
    [[ $actual_program == "$program" || $actual_program == "$program (deleted)" ]]
}

read_process() {
    local record="$state_dir/$1.pid"
    local -a fields
    [[ -f $record ]] || return 1
    mapfile -t fields < "$record" || return 1
    [[ ${#fields[@]} == 4 && ${fields[2]} == /* ]] || return 1
    tracked_pid=${fields[0]}
    tracked_start=${fields[1]}
    tracked_program=${fields[2]}
    tracked_config=${fields[3]}
    owns_process "$tracked_pid" "$tracked_start" "$tracked_program"
}

stop_service() {
    local service=$1 deadline
    if ! read_process "$service"; then
        rm -f -- "$state_dir/$service.pid" || return 1
        printf '%s is stopped.\n' "$service"
        return 0
    fi

    if ! kill -TERM -- "$tracked_pid" 2>/dev/null &&
        owns_process "$tracked_pid" "$tracked_start" "$tracked_program"; then
        printf 'Could not signal %s (PID %s).\n' "$service" "$tracked_pid" >&2
        return 1
    fi

    deadline=$((SECONDS + 5))
    while owns_process "$tracked_pid" "$tracked_start" "$tracked_program"; do
        if (( SECONDS >= deadline )); then
            printf '%s did not exit after SIGTERM (PID %s). See %s/%s.log.\n' \
                "$service" "$tracked_pid" "$state_dir" "$service" >&2
            return 1
        fi
        sleep 0.1
    done
    rm -f -- "$state_dir/$service.pid" || return 1
    printf '%s stopped.\n' "$service"
}

start_service() {
    local service=$1 program
    local log="$state_dir/$1.log" record="$state_dir/$1.pid"
    local pid start_time deadline listeners

    program=$(realpath -e -- "$bin_dir/${programs[$service]}") || return 1
    if read_process "$service"; then
        if [[ $tracked_program != "$program" || $tracked_config != "$config" ]]; then
            printf '%s already uses %s with %s. Stop it before changing settings.\n' \
                "$service" "$tracked_program" "$tracked_config" >&2
            return 1
        fi
        printf '%s is already running (PID %s).\n' "$service" "$tracked_pid"
        return 0
    fi

    # Close the inherited lock descriptor so the background process cannot hold it.
    nohup "$bin_dir/${programs[$service]}" "$config" </dev/null >> "$log" 2>&1 9>&- &
    pid=$!
    if ! start_time=$(process_start_time "$pid"); then
        printf '%s exited during startup. See %s.\n' "$service" "$log" >&2
        return 1
    fi
    if ! printf '%s\n' "$pid" "$start_time" "$program" "$config" > "$record.tmp" ||
        ! mv -f -- "$record.tmp" "$record"; then
        if [[ $(process_start_time "$pid") == "$start_time" ]]; then
            kill -TERM -- "$pid" 2>/dev/null || true
        fi
        rm -f -- "$record.tmp"
        printf 'Could not record %s (PID %s).\n' "$service" "$pid" >&2
        return 1
    fi
    started+=("$service")

    # Confirm that this specific process is listening without opening a connection.
    deadline=$((SECONDS + 5))
    while [[ $(process_start_time "$pid") == "$start_time" ]]; do
        if ! listeners=$(ss -H -ltnp); then
            break
        fi
        if [[ $listeners == *"pid=$pid,"* ]] && owns_process "$pid" "$start_time" "$program"; then
            printf '%s started (PID %s). Log: %s\n' "$service" "$pid" "$log"
            return 0
        fi
        (( SECONDS < deadline )) || break
        sleep 0.1
    done
    printf '%s did not start listening. See %s.\n' "$service" "$log" >&2
    return 1
}

has_programs() {
    local dir=$1 service
    for service in "${services[@]}"; do
        [[ -f $dir/${programs[$service]} && -x $dir/${programs[$service]} ]] || return 1
    done
}

rollback_start() {
    local index
    for (( index=${#started[@]}-1; index>=0; --index )); do
        stop_service "${started[index]}" || true
    done
}

umask 077
mkdir -p -- "$state_dir"
state_dir=$(realpath -e -- "$state_dir")
exec 9> "$state_dir/.lock"
flock -x 9

case "$action" in
    start)
        [[ -f $config && -r $config ]] || die "Cannot read configuration: $config"
        config=$(realpath -e -- "$config")
        command -v ss >/dev/null || die 'Startup checks require ss (iproute2).'
        if [[ -z $bin_dir ]]; then
            for build in ninja-debug make-debug ninja-release; do
                if has_programs "$root/build/$build/bin"; then
                    bin_dir="$root/build/$build/bin"
                    break
                fi
            done
            bin_dir=${bin_dir:-"$root/build/ninja-debug/bin"}
        fi
        has_programs "$bin_dir" || die "Missing requested executables in $bin_dir. Build the requested services or pass --bin-dir."
        bin_dir=$(realpath -e -- "$bin_dir")

        started=()
        trap rollback_start EXIT
        trap 'exit 130' INT
        trap 'exit 143' TERM
        for service in "${services[@]}"; do
            start_service "$service" || exit 1
        done
        trap - EXIT INT TERM
        ;;
    stop)
        result=0
        for service in "${services[@]}"; do
            stop_service "$service" || result=1
        done
        exit "$result"
        ;;
    status)
        for service in "${services[@]}"; do
            if read_process "$service"; then
                printf '%s is running (PID %s). Config: %s\n' "$service" "$tracked_pid" "$tracked_config"
            else
                printf '%s is stopped.\n' "$service"
            fi
        done
        ;;
esac
