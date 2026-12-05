#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <errno.h>
#include <time.h>
#include <glob.h>
#include <iostream>
#include <string>
#include <vector>
#include "command.h"
#include "tokenizer.h"

// These two functions prepare a log line without printf.
int putText(char *buffer, int pos, const char *text)
{
    while (*text != '\0')
    {
        buffer[pos++] = *text;
        text++;
    }
    return pos;
}

int putNumber(char *buffer, int pos, long number)
{
    char digits[30];
    int count = 0;

    do
    {
        digits[count++] = '0' + number % 10;
        number /= 10;
    } while (number > 0);

    while (count > 0)
        buffer[pos++] = digits[--count];

    return pos;
}

void writeChildLog(pid_t pid, int status)
{
    char buffer[160];
    int pos = 0;
    struct timespec currentTime;

    pos = putText(buffer, pos, "PID: ");
    pos = putNumber(buffer, pos, pid);

    if (clock_gettime(CLOCK_REALTIME, &currentTime) == 0)
    {
        pos = putText(buffer, pos, " | Time: ");
        pos = putNumber(buffer, pos, currentTime.tv_sec);
    }

    if (WIFEXITED(status))
    {
        pos = putText(buffer, pos, " | Exit Code: ");
        pos = putNumber(buffer, pos, WEXITSTATUS(status));
    }
    else if (WIFSIGNALED(status))
    {
        pos = putText(buffer, pos, " | Signal: ");
        pos = putNumber(buffer, pos, WTERMSIG(status));
    }

    buffer[pos++] = '\n';
    int file = open("child_log.txt", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (file >= 0)
    {
        write(file, buffer, pos);
        close(file);
    }
}

void handleChild(int)
{
    int savedError = errno;
    int status;
    pid_t pid;

    while ((pid = waitpid(-1, &status, WNOHANG)) > 0)
        writeChildLog(pid, status);

    errno = savedError;
}

void deleteSimpleCommand(SimpleCommand *sc)
{
    for (int i = 0; i < sc->_numberOfArguments; i++)
        free(sc->_arguments[i]);

    free(sc->_arguments);
    delete sc;
}

void insertWord(SimpleCommand *sc, const std::string &word, bool inQuotes)
{
    // Only expand * and ? outside quotes.
    if (!inQuotes && word.find_first_of("*?") != std::string::npos)
    {
        glob_t list = {};
        int result = glob(word.c_str(), GLOB_NOCHECK, NULL, &list);

        if (result == 0)
        {
            for (size_t k = 0; k < list.gl_pathc; k++)
                sc->insertArgument(strdup(list.gl_pathv[k]));
        }
        else
        {
            sc->insertArgument(strdup(word.c_str()));
        }
        globfree(&list);
    }
    else
    {
        sc->insertArgument(strdup(word.c_str()));
    }
}

void parse(std::vector<Token> &tokens)
{
    Command cmd;
    SimpleCommand *simple = new SimpleCommand();
    bool badCommand = false;

    for (size_t i = 0; i < tokens.size(); i++)
    {
        TokenType type = tokens[i].type;
        if (type == TOKEN_EOF)
            break;

        if (type == TOKEN_COMMAND || type == TOKEN_ARGUMENT)
        {
            std::string word = tokens[i].value;
            bool inQuotes = false;

            if (!word.empty() && word[0] == '"')
            {
                inQuotes = true;
                while (word.size() == 1 || word.back() != '"')
                {
                    if (i + 1 >= tokens.size() ||
                        tokens[i + 1].type == TOKEN_EOF)
                    {
                        printf("Error: Unclosed quotes\n");
                        badCommand = true;
                        break;
                    }
                    word += " " + tokens[++i].value;
                }
                if (badCommand)
                    break;

                word = word.substr(1, word.size() - 2);
            }
            insertWord(simple, word, inQuotes);
        }
        else if (type == TOKEN_PIPE)
        {
            if (simple->_numberOfArguments == 0)
            {
                printf("Error: Invalid pipe\n");
                badCommand = true;
                break;
            }
            cmd.insertSimpleCommand(simple);
            simple = new SimpleCommand();
        }
        else if (type == TOKEN_REDIRECT || type == TOKEN_APPEND ||
                 type == TOKEN_INPUT || type == TOKEN_ERROR ||
                 type == TOKEN_REDIRECT_AND_ERROR)
        {
            if (i + 1 >= tokens.size() ||
                (tokens[i + 1].type != TOKEN_COMMAND &&
                 tokens[i + 1].type != TOKEN_ARGUMENT))
            {
                printf("Error: Missing file name\n");
                badCommand = true;
                break;
            }

            char *file = strdup(tokens[++i].value.c_str());

            if (type == TOKEN_INPUT)
            {
                free(cmd._inputFile);
                cmd._inputFile = file;
            }
            else if (type == TOKEN_ERROR)
            {
                free(cmd._errFile);
                cmd._errFile = file;
                cmd._out_error = 0;
            }
            else
            {
                free(cmd._outFile);
                cmd._outFile = file;
                cmd._append = (type != TOKEN_REDIRECT);
                cmd._out_error = (type == TOKEN_REDIRECT_AND_ERROR);

                if (cmd._out_error)
                {
                    free(cmd._errFile);
                    cmd._errFile = strdup(file);
                }
            }
        }
        else if (type == TOKEN_BACKGROUND)
        {
            if (i + 1 >= tokens.size() ||
                tokens[i + 1].type != TOKEN_EOF)
            {
                printf("Error: Invalid background\n");
                badCommand = true;
                break;
            }
            cmd._background = 1;
        }
    }

    if (!badCommand && simple->_numberOfArguments > 0)
    {
        cmd.insertSimpleCommand(simple);
        simple = NULL;
    }
    else if (!badCommand && cmd._numberOfSimpleCommands > 0)
    {
        printf("Error: Incomplete pipe\n");
        badCommand = true;
    }

    if (simple != NULL)
        deleteSimpleCommand(simple);

    if (!badCommand && cmd._numberOfSimpleCommands > 0)
        cmd.execute();
    else
        cmd.clear();

    free(cmd._simpleCommands);
}

SimpleCommand::SimpleCommand()
{
    _numberOfArguments = 0;
    _numberOfAvailableArguments = 5;
    _arguments = (char **)malloc(5 * sizeof(char *));
}

void SimpleCommand::insertArgument(char *argument)
{
    if (_numberOfArguments + 1 >= _numberOfAvailableArguments)
    {
        _numberOfAvailableArguments *= 2;
        _arguments = (char **)realloc(_arguments,
                    _numberOfAvailableArguments * sizeof(char *));
    }

    _arguments[_numberOfArguments] = argument;
    _numberOfArguments++;
    _arguments[_numberOfArguments] = NULL;
}

Command::Command()
{
    _numberOfSimpleCommands = 0;
    _numberOfAvailableSimpleCommands = 2;
    _simpleCommands = (SimpleCommand **)malloc(2 * sizeof(SimpleCommand *));
    _outFile = NULL;
    _inputFile = NULL;
    _errFile = NULL;
    _background = 0;
    _append = 0;
    _out_error = 0;
}

void Command::insertSimpleCommand(SimpleCommand *simple)
{
    if (_numberOfSimpleCommands == _numberOfAvailableSimpleCommands)
    {
        _numberOfAvailableSimpleCommands *= 2;
        _simpleCommands = (SimpleCommand **)realloc(_simpleCommands,
                 _numberOfAvailableSimpleCommands * sizeof(SimpleCommand *));
    }

    _simpleCommands[_numberOfSimpleCommands] = simple;
    _numberOfSimpleCommands++;
}

void Command::clear()
{
    for (int i = 0; i < _numberOfSimpleCommands; i++)
        deleteSimpleCommand(_simpleCommands[i]);

    free(_outFile);
    free(_inputFile);
    free(_errFile);

    _outFile = NULL;
    _inputFile = NULL;
    _errFile = NULL;
    _numberOfSimpleCommands = 0;
    _background = 0;
    _append = 0;
    _out_error = 0;
}

void Command::print()
{
    printf("\n              COMMAND TABLE\n\n");
    printf("  #   Simple Commands\n");
    printf("  --- ------------------------------------------------\n");

    for (int i = 0; i < _numberOfSimpleCommands; i++)
    {
        printf("  %-3d ", i);
        for (int j = 0; j < _simpleCommands[i]->_numberOfArguments; j++)
            printf("\"%s\" ", _simpleCommands[i]->_arguments[j]);
        printf("\n");
    }

    printf("\n  Output: %s\n", _outFile ? _outFile : "default");
    printf("  Input: %s\n", _inputFile ? _inputFile : "default");
    printf("  Error: %s\n", _errFile ? _errFile : "default");
    printf("  Background: %s\n\n", _background ? "YES" : "NO");
}

void Command::execute()
{
    if (_numberOfSimpleCommands == 0)
    {
        clear();
        return;
    }

    char *name = _simpleCommands[0]->_arguments[0];

    // Built-in commands run in the shell process.
    if (_numberOfSimpleCommands == 1 && strcmp(name, "exit") == 0)
    {
        printf("Good bye!!\n");
        clear();
        exit(0);
    }
    if (_numberOfSimpleCommands == 1 && strcmp(name, "cd") == 0)
    {
        char *path = getenv("HOME");
        if (_simpleCommands[0]->_numberOfArguments > 1)
            path = _simpleCommands[0]->_arguments[1];

        if (path == NULL || chdir(path) < 0)
            perror("cd");

        clear();
        return;
    }

    // Block SIGCHLD while creating and waiting for foreground children.
    sigset_t blockSet, oldSet;
    sigemptyset(&blockSet);
    sigaddset(&blockSet, SIGCHLD);
    sigprocmask(SIG_BLOCK, &blockSet, &oldSet);

    int errorFile = -1;
    if (_errFile != NULL)
    {
        int mode = _out_error ? O_APPEND : O_TRUNC;
        errorFile = open(_errFile, O_WRONLY | O_CREAT | mode, 0644);
        if (errorFile < 0)
        {
            perror("error file");
            sigprocmask(SIG_SETMASK, &oldSet, NULL);
            clear();
            return;
        }
    }

    int oldPipe = -1;
    bool failed = false;
    std::vector<pid_t> childPids;

    for (int i = 0; i < _numberOfSimpleCommands; i++)
    {
        int pipeFd[2] = {-1, -1};
        bool last = (i == _numberOfSimpleCommands - 1);

        if (!last && pipe(pipeFd) < 0)
        {
            perror("pipe");
            failed = true;
            break;
        }

        pid_t pid = fork();
        if (pid < 0)
        {
            perror("fork");
            if (pipeFd[0] != -1) close(pipeFd[0]);
            if (pipeFd[1] != -1) close(pipeFd[1]);
            failed = true;
            break;
        }

        if (pid == 0)
        {
            sigprocmask(SIG_SETMASK, &oldSet, NULL);
            signal(SIGINT, SIG_DFL);

            // Connect pipe ends to stdin and stdout.
            if (oldPipe != -1 && dup2(oldPipe, STDIN_FILENO) < 0)
                _exit(1);
            if (pipeFd[1] != -1 && dup2(pipeFd[1], STDOUT_FILENO) < 0)
                _exit(1);

            if (oldPipe != -1) close(oldPipe);
            if (pipeFd[0] != -1) close(pipeFd[0]);
            if (pipeFd[1] != -1) close(pipeFd[1]);

            // Input file belongs to the first command.
            if (i == 0 && _inputFile != NULL)
            {
                int input = open(_inputFile, O_RDONLY);
                if (input < 0) { perror("input"); _exit(1); }
                if (dup2(input, STDIN_FILENO) < 0) _exit(1);
                close(input);
            }

            // Output file belongs to the last command.
            if (last && _outFile != NULL)
            {
                if (_out_error)
                {
                    if (dup2(errorFile, STDOUT_FILENO) < 0) _exit(1);
                }
                else
                {
                    int mode = _append ? O_APPEND : O_TRUNC;
                    int output = open(_outFile, O_WRONLY | O_CREAT | mode, 0644);
                    if (output < 0) { perror("output"); _exit(1); }
                    if (dup2(output, STDOUT_FILENO) < 0) _exit(1);
                    close(output);
                }
            }

            if (errorFile != -1)
            {
                if (dup2(errorFile, STDERR_FILENO) < 0) _exit(1);
                close(errorFile);
            }

            execvp(_simpleCommands[i]->_arguments[0],
                   _simpleCommands[i]->_arguments);
            perror("execvp");
            _exit(1);
        }

        childPids.push_back(pid);
        if (oldPipe != -1) close(oldPipe);
        if (pipeFd[1] != -1) close(pipeFd[1]);
        oldPipe = pipeFd[0];
    }

    if (oldPipe != -1) close(oldPipe);
    if (errorFile != -1) close(errorFile);

    if (!_background || failed)
    {
        for (size_t i = 0; i < childPids.size(); i++)
        {
            int status;
            pid_t result;
            do
            {
                result = waitpid(childPids[i], &status, 0);
            } while (result < 0 && errno == EINTR);

            if (result > 0)
                writeChildLog(result, status);
        }
    }

    sigprocmask(SIG_SETMASK, &oldSet, NULL);
    clear();
}

void Command::prompt()
{
    std::string input;
    while (true)
    {
        printf("myshell>");
        fflush(stdout);

        if (!std::getline(std::cin, input))
            break;

        std::vector<Token> tokens = tokenize(input);
        parse(tokens);
    }
}

Command Command::_currentCommand;
SimpleCommand *Command::_currentSimpleCommand;

int main()
{
    signal(SIGINT, SIG_IGN);

    struct sigaction action = {};
    action.sa_handler = handleChild;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART | SA_NOCLDSTOP;

    if (sigaction(SIGCHLD, &action, NULL) < 0)
    {
        perror("sigaction");
        return 1;
    }

    Command::_currentCommand.prompt();
    free(Command::_currentCommand._simpleCommands);
    return 0;
}
