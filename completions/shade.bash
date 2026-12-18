# bash completion for shade

_shade_targets()
{
	{ shade list 2>/dev/null | cut -d' ' -f1; printf '%s\n' kbd displays all; } | sort -u
}

_shade()
{
	local cur prev words cword i cmd= nargs=0
	_init_completion || return

	for ((i = 1; i < cword; i++)); do
		case ${words[i]} in
		-t) ((i++)) ;;
		-*) ;;
		*) if [[ -z $cmd ]]; then cmd=${words[i]}; else ((nargs++)); fi ;;
		esac
	done

	[[ $prev == -t ]] && return

	case $cmd in
	'')
		if [[ $cur == -* ]]; then
			COMPREPLY=($(compgen -W '-q -f -t -v' -- "$cur"))
		else
			COMPREPLY=($(compgen -W 'list get set up down dim restore' -- "$cur"))
		fi ;;
	get|restore)
		COMPREPLY=($(compgen -W "$(_shade_targets)" -- "$cur")) ;;
	set|up|down|dim)
		((nargs > 0)) && COMPREPLY=($(compgen -W "$(_shade_targets)" -- "$cur")) ;;
	esac
}
complete -F _shade shade
