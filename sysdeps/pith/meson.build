# Pith OS sysdeps for mlibc (plan 03-05).
#
# Provides POSIX file I/O, process lifecycle, and VM mapping by routing
# through the Pith IPC kernel ABI to the VFS server (ADR-0017, ADR-0020).

sysdep_supported_options = {
	'posix': true,
	'linux': false,
	'glibc': false,
	'bsd': false,
}

# Make abi-bits headers available to the rtld component too.
# (libc_include_dirs is already set in the top-level meson.build.)
rtld_include_dirs += include_directories('include')

libc_sources += files(
	'generic/sysdeps.cpp',
	'generic/entry.cpp',
	'generic/ioctl.cpp',
)

# The RTLD (dynamic linker) needs sysdep functions too.
rtld_dso_sources += files(
	'generic/sysdeps.cpp',
)

if not no_headers
	install_headers(
		'include/abi-bits/pid_t.h',
		'include/abi-bits/stat.h',
		'include/abi-bits/fcntl.h',
		'include/abi-bits/errno.h',
		'include/abi-bits/seek-whence.h',
		'include/abi-bits/vm-flags.h',
		'include/abi-bits/limits.h',
		'include/abi-bits/signal.h',
		'include/abi-bits/uid_t.h',
		'include/abi-bits/gid_t.h',
		'include/abi-bits/mode_t.h',
		'include/abi-bits/clockid_t.h',
		'include/abi-bits/auxv.h',
		'include/abi-bits/wait.h',
		'include/abi-bits/sigevent.h',
		'include/abi-bits/sigval.h',
		'include/abi-bits/ino_t.h',
		'include/abi-bits/dev_t.h',
		'include/abi-bits/blkcnt_t.h',
		'include/abi-bits/blksize_t.h',
		'include/abi-bits/nlink_t.h',
		'include/abi-bits/access.h',
		'include/abi-bits/ioctls.h',
		'include/abi-bits/termios.h',
		'include/abi-bits/poll.h',
		'include/abi-bits/socket.h',
		'include/abi-bits/socklen_t.h',
		'include/abi-bits/in.h',
		'include/abi-bits/resource.h',
		'include/abi-bits/suseconds_t.h',
		'include/abi-bits/time.h',
		subdir: 'abi-bits',
	)
endif

if not headers_only
	crt = custom_target('crt1',
		build_by_default: true,
		command: c_compiler.cmd_array() + ['-c', '-o', '@OUTPUT@', '@INPUT@'],
		input: files('crt1.S'),
		output: 'crt1.o',
		install: true,
		install_dir: get_option('libdir'),
	)
endif
