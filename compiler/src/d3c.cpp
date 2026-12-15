#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

using namespace std;

#ifndef INCLUDE_SDK
	#define INCLUDE_SDK	1
#endif

#ifndef LIB_PATH
	#define LIB_PATH "None"
#endif

#ifndef D3C_BUILD_VERSION
	#define D3C_BUILD_VERSION 0
#endif

#ifndef GPU_ACCELERATION
	#define GPU_ACCELERATION 0
#endif

#if INCLUDE_SDK == 1
extern "C"
{
	extern const unsigned char _binary_obj_sdk_a_start[];
	extern const unsigned char _binary_obj_sdk_a_end[];

	extern const unsigned char _binary_linker_ld_start[];
	extern const unsigned char _binary_linker_ld_end[];

	extern const unsigned char _binary_vc4_qinc_start[];
	extern const unsigned char _binary_vc4_qinc_end[];
}


int	vc4asm_main(int argc, char **argv);


static int	create_embedded_archive(const char *name, const unsigned char *begin, const unsigned char *end)
{
	const size_t size = static_cast<size_t>(end - begin);
	int fd = memfd_create(name, 0);
	if (fd == -1)
	{
		perror("memfd_create");
		return -1;
	}

	const unsigned char *ptr = begin;
	size_t remaining = size;
	while (remaining > 0)
	{
		ssize_t written = write(fd, ptr, remaining);
		if (written == -1)
		{
			if (errno == EINTR)
				continue;

			perror("write");
			close(fd);
			return -1;
		}

		ptr += written;
		remaining -= static_cast<size_t>(written);
	}
	return fd;
}

static bool	write_embedded_file(const string &path, const unsigned char *begin, const unsigned char *end)
{
	int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
	if (fd == -1)
	{
		perror("open embedded vc4.qinc");
		return false;
	}

	const unsigned char *ptr = begin;
	size_t remaining = static_cast<size_t>(end - begin);
	while (remaining > 0)
	{
		ssize_t written = write(fd, ptr, remaining);
		if (written == -1)
		{
			if (errno == EINTR)
				continue;
			perror("write embedded vc4.qinc");
			close(fd);
			unlink(path.c_str());
			return false;
		}
		ptr += written;
		remaining -= static_cast<size_t>(written);
	}
	close(fd);
	return true;
}
#endif

int main(int argc, char **argv)
{
	if (argc == 1)
	{
		cerr << "\033[31mERROR\033[0m: Usage:                    " << argv[0] << " [options] file..." << endl;
		cerr << "       GPU code compilation:     " << argv[0] << " --gpu mycode.qasm -o mycode.bin" << endl;
		cerr << "       Project Init:             " << argv[0] << " init project_name" << endl;
		return 1;
	}

	if (strcmp(argv[1], "init") == 0)
	{
		if (argc != 3)
		{
			cerr << "\033[31mERROR\033[0m: Usage " + (string)argv[0] + " init project_name" << endl;
			return 1;
		}
		string project_name = (string)argv[2];
		if (project_name.find(' ') != std::string::npos || project_name.find('&') != std::string::npos || project_name.find(';') != std::string::npos || project_name.find('|') != std::string::npos || project_name.find('$') != std::string::npos)
		{
			cerr << "\033[31mERROR\033[0m: Invalid project name!" << endl;
			return 1;
		}
		string command = "mkdir " + project_name + "&& cp -r " + string(LIB_PATH) + "/template/* " + project_name;
		int ret = system(command.c_str());
		if (ret != 0)
		{
			cerr << "\033[31mERROR\033[0m: Could not initialize new project from template" << endl;
			return 1;
		}

		cout << "\033[32mSUCCESS\033[0m: Successfully initialized a new blank d3m0n project!" << endl;
		return 0;
	}

	bool compile_only = false;
	for (int i = 1; i < argc; ++i)
	{
		if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0)
		{
			cout << "d3c: the official d3m0n os compiler" << endl;
			cout << "\033[30m" << "\tBUILD VERSION:    " << "\033[0m" << D3C_BUILD_VERSION << endl;
			cout << "\033[30m" << "	SDK LOADED:       " << "\033[0m" << (INCLUDE_SDK?"\033[32mYes":"\033[31mNo") << "\033[0m" << endl;
			cout << "\033[30m" << "	SDK PATH:         " << "\033[0m" << LIB_PATH << "/sdk/" << endl;
			cout << "\033[30m" << "	TEMPLATE PATH:    " << "\033[0m" << LIB_PATH << "/template/" << endl;
			cout << "\033[30m" << "	AUTHOR:           " << "\033[0m" << "4re5 group" << "\033[0m" << endl;
			return 0;
		}
		if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "-E") == 0 || strcmp(argv[i], "-S") == 0)
		{
			compile_only = true;
			break;
		}
		if (strcmp(argv[i], "--gpu") == 0) // compile using vc4asm, only args after --gpu are processed by vc4asm
		{
			#if INCLUDE_SDK == 1
			cout << "\033[35md3c GPU\033[0m: " << "Compiling to VideoCore IV machine code..." << endl;
			char include_dir[] = "/tmp/d3c-vc4inc-XXXXXX";
			if (!mkdtemp(include_dir))
			{
				perror("mkdtemp vc4asm include directory");
				return 1;
			}
			const string include_file = string(include_dir) + "/vc4.qinc";
			if (!write_embedded_file(include_file, _binary_vc4_qinc_start, _binary_vc4_qinc_end))
			{
				rmdir(include_dir);
				return 1;
			}
			vector<string> gpu_arguments;
			gpu_arguments.emplace_back(argv[i]);
			gpu_arguments.emplace_back("-I");
			gpu_arguments.emplace_back(string(include_dir) + "/");
			for (int j = i + 1; j < argc; ++j)
				gpu_arguments.emplace_back(argv[j]);
			vector<char *> gpu_argv;
			for (string &argument : gpu_arguments)
				gpu_argv.push_back(const_cast<char *>(argument.c_str()));
			gpu_argv.push_back(nullptr);
			const int result = vc4asm_main(static_cast<int>(gpu_argv.size() - 1), gpu_argv.data());
			unlink(include_file.c_str());
			rmdir(include_dir);
			return result;
			#else
			cerr << "\033[31md3c GPU\033[0m: " << "SDK unavailable, could not compile GPU code using vc4asm" << endl;
			#endif
		}
	}

	#if INCLUDE_SDK == 1
	int fd_sdk_a = -1;
	int fd_linker = -1;
	if (!compile_only)
	{
		fd_sdk_a = create_embedded_archive("d3m0n_sdk.a", _binary_obj_sdk_a_start, _binary_obj_sdk_a_end);
		if (fd_sdk_a == -1)
		{
			cerr << "\033[31mERROR\033[0m: Could not allocate d3m0n OS SDK" << endl;
			return 1;
		}
		fd_linker = create_embedded_archive("linker.ld", _binary_linker_ld_start, _binary_linker_ld_end);
		if (fd_linker == -1)
		{
			close(fd_sdk_a);
			cerr << "\033[31mERROR\033[0m: Could not allocate d3m0n OS linker script" << endl;
			return 1;
		}
	}
	#endif

	vector<string> arguments;
	arguments.emplace_back("arm-none-eabi-g++");
	arguments.emplace_back("-ffreestanding");
	arguments.emplace_back("-nostdlib");
	arguments.emplace_back("-fpic");
	arguments.emplace_back("-fpie");
	arguments.emplace_back("-mcpu=cortex-a53");
	arguments.emplace_back("-marm");
	arguments.emplace_back("-DGPU_ACCELERATION=" + to_string(GPU_ACCELERATION));
	arguments.emplace_back("-DD3C_COMPILER_BUILD_VERSION=" + to_string(D3C_BUILD_VERSION));
	arguments.emplace_back("-O2");
	#if INCLUDE_SDK == 1
	arguments.emplace_back("-I" + (string)LIB_PATH + "/sdk");
	#endif
	if (!compile_only)
		arguments.emplace_back("-Wl,-e,_start");

	for (int i = 1; i < argc; ++i)
		arguments.emplace_back(argv[i]);

	
	if (!compile_only)
	{
		int use_group = 0;
		
		#if INCLUDE_SDK == 1
		arguments.emplace_back("-Wl,--start-group");
		const string sdk_archive = "/proc/self/fd/" + to_string(fd_sdk_a);
		arguments.emplace_back(sdk_archive);
		use_group = 1;
		#endif
		
		arguments.emplace_back("-lgcc");
		arguments.emplace_back("-lsupc++");
		if (use_group)
			arguments.emplace_back("-Wl,--end-group");

		#if INCLUDE_SDK == 1
		const string linker_archive = "/proc/self/fd/" + to_string(fd_linker);
		arguments.emplace_back("-T");
		arguments.emplace_back(linker_archive);
		//arguments.emplace_back("-Wl,-Map=test_app.map");
		#endif
	}
	

	vector<char *> exec_args;
	for (string &arg : arguments)
		exec_args.push_back(const_cast<char *>(arg.data()));
	exec_args.push_back(nullptr);


	cout << "\033[36m";
	for (char **p = exec_args.data(); *p; ++p)
		cout << *p << ' ';
	cout << "\033[0m\n";
	execvp("arm-none-eabi-gcc", exec_args.data());
	perror("execvp");

	#if INCLUDE_SDK == 1
	if (fd_linker != -1)
		close(fd_linker);
	if (fd_sdk_a)
		close(fd_sdk_a);
	#endif

	return 1;
}
