# Mini Shell

A simple command-line shell implemented in **C++** on **Linux** as an Operating Systems project.

The project demonstrates fundamental operating system concepts, including process creation, process management, inter-process communication, and input/output redirection.

## Features

- **Command Execution:** Executes external programs using `fork()`, `execvp()`, and `waitpid()`.
- **Built-in Commands:** Supports `cd` and `exit`.
- **Pipes:** Supports connecting commands using pipes (`|`).
- **I/O Redirection:**
  - Input redirection (`<`)
  - Output redirection (`>`)
  - Append output (`>>`)
  - Error redirection (`2>`)
- **Background Execution:** Supports running commands in the background using `&`.
- **Signal Handling:** Handles signals such as `SIGINT` and `SIGCHLD`.
- **Wildcard Expansion:** Supports basic wildcard expansion.
- **Process Logging:** Tracks child process information.

## Technologies Used

- C++
- Linux
- POSIX System Calls
- Makefile

## Project Structure

```text
mini-shell/
├── command.cc
├── command.h
├── tokenizer.cc
├── tokenizer.h
├── Makefile
└── README.md
```

## Requirements

- Linux operating system
- G++ compiler
- GNU Make

## How to Build

Clone the repository:

```bash
git clone https://github.com/antoniosabdelmassih-prog/mini-shell.git
```

Navigate to the project directory:

```bash
cd mini-shell
```

Compile the project:

```bash
make
```

## How to Run

After compilation, execute:

```bash
./myshell
```

## Example Commands

```bash
ls
pwd
cd ..
ls | grep cpp
echo Hello > output.txt
cat < output.txt
sleep 5 &
```

To exit the shell:

```bash
exit
```

## Learning Outcomes

Through this project, I gained practical experience with:

- Process creation and management.
- System calls and process synchronization.
- Inter-process communication using pipes.
- File descriptor manipulation and I/O redirection.
- Signal handling in Linux.
- Building and organizing C++ projects using Makefiles.

## Limitations

This is an educational shell implementation, not a full replacement for Bash. It supports a simplified command syntax and has limited handling of spaces and quotation marks.

## Author

**Antonios Abdelmassih**

[GitHub Profile](https://github.com/antoniosabdelmassih-prog)
