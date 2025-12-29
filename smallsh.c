// Name: Jayson Gaa
// ONID: gaaj

#define _BSD_SOURCE
#define _GNU_SOURCE
#define _POSIX_SOURCE
#define _XOPEN_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>

// Struct definition for the users input
typedef struct {
    char *args[512];
    char inputFile[512];
    char outputFile[512];
    int backgroundMode;
    int num_args;
} UserInput;


// Global Variables
struct sigaction sigCtrlZ, sigCtrlC;    // Signal Handlers
volatile sig_atomic_t isForeground = 0;    // Flag to indicate if shell is in foreground mode
volatile pid_t currentChildPid = -2;    //PID of current running child processes
int childPids[50];      // Array keeps track of background child process PID
int numChildPids = 0;   // Counter for num of background child proceses
int globalStatus = 0;   // Gloabal variable to store status of last foreground process
int backgroundStatus = 0;     // Global variable to store status of last background process


// Function to flush the input, output, and error streams
void flushStreams() {
    fflush(stdin);  // Flush the input stream
    fflush(stdout); // Flush the output stream
    fflush(stderr); // Flush the error stream
}


// Signal handler for termination signals (e.g., SIGINT)
void handleTerminateSignal(int sig) {
    (void) sig; // Suppress unused parameter warning
    char msg[] = "\nTerminated by signal 2.\n";
    write(STDOUT_FILENO, msg, sizeof(msg)); // Write termination message to stdout
    kill(currentChildPid, 2); // Send SIGINT signal to the current child process
}


// Activate foreground mode and print message to indicate activation
void enterForegroundMode() {
    isForeground = 1; // Set foreground mode flag to true
    char message[] = "\nEntering foreground-only mode (& is now ignored)\n: ";
    write(STDOUT_FILENO, message, sizeof(message)); // Write message to stdout
}


// Inactivates foreground mode and prints message indcating exit
void exitForegroundMode() {
    isForeground = 0;
    char message[] = "\nExiting foreground-only mode\n: ";
    write(STDOUT_FILENO, message, sizeof(message));
}


// Kill all child processes
void killAllChildren() {
    for (int i = 0; i < 50; ++i) {
        if (childPids[i] != -1) { // Check if the PID is valid
            kill(childPids[i], SIGINT); // Send SIGINT signal to terminate the child process
        }
    }
}


// Add a child PID to the list and return success status
int addChildPid(int pid) {
    childPids[numChildPids++] = pid; // Add the PID to the array and increment the count
    return 0; // Return success status
}


// Check and handle background child processes that have finished
void checkBackgroundChildren() {
    int tempStatus = -2; // Temporary status variable
    for (int i = 0; i < 50; ++i) {
        if (childPids[i] > 0) { // Check if the PID is valid
            pid_t donePid = waitpid(childPids[i], &tempStatus, WNOHANG); // Check if the child process has finished
           
            if (donePid > 0) { // If a child process has finished
                currentChildPid = donePid; // Update the current child PID
                childPids[i] = 0; // Reset the PID in the array
                numChildPids--; // Decrement the count of child processes
               
                if (WIFEXITED(tempStatus)) { // Check if the process exited normally
                    printf("Background pid %d is done: exit value %d\n", donePid, WEXITSTATUS(tempStatus)); // Print exit status
                } else { // If the process was terminated by a signal
                    printf("Background pid %d is done: terminated by signal %d\n", donePid, WTERMSIG(tempStatus)); // Print termination signal
                    globalStatus = tempStatus; // Update the global status
                }
                flushStreams(); // Flush the streams
            }
        }
    }
}


// Set up input/output redirection for the process
int setupRedirection(UserInput *input) {
    // Check if input redirection is required
    if (input->inputFile[0] != '\0') {
        // Open the input file for reading
        int fd = open(input->inputFile, O_RDONLY, 0755);
        if (fd == -1) {
            // Print error message if file cannot be opened
            fprintf(stderr, "Cannot open %s for input.\n", input->inputFile);
            flushStreams(); // Flush the streams
            return 1; // Return error status
        }
        // Redirect stdin to the input file
        if (fd != STDIN_FILENO) {
            dup2(fd, STDIN_FILENO);
        }
        // Close the file descriptor
        close(fd);
    }

    // Check if output redirection is required
    if (input->outputFile[0] != '\0') {
        // Open the output file for writing (create if it doesn't exist, truncate if it does)
        int fd = open(input->outputFile, O_CREAT | O_WRONLY | O_TRUNC, 0755);
        if (fd == -1) {
            // Print error message if file cannot be opened
            fprintf(stderr, "Cannot open %s for output.\n", input->outputFile);
            flushStreams(); // Flush the streams
            return 1; // Return error status
        }
        // Redirect stdout to the output file
        if (fd != STDOUT_FILENO) {
            dup2(fd, STDOUT_FILENO);
        }
        // Close the file descriptor
        close(fd);
    }

    // Check if the process is running in background mode and needs redirection to /dev/null
    if (input->backgroundMode == 1) {
        // Open /dev/null for writing
        int fd = open("/dev/null", O_WRONLY, 0755);
        if (fd == -1) {
            // Print error message if /dev/null cannot be opened
            fprintf(stderr, "Cannot open /dev/null.\n");
            flushStreams(); // Flush the streams
            return 1; // Return error status
        }
        // Redirect stdin and stdout to /dev/null if not already done
        if (fd != STDIN_FILENO && fd != STDOUT_FILENO) {
            dup2(fd, STDIN_FILENO);
            dup2(fd, STDOUT_FILENO);
        }
        // Close the file descriptor
        close(fd);
    }
    return 0; // Return success status
}


// Parses the user input from the shell prompt
int parseUserInput(UserInput *input) {
    char temp[2049]; 
    memset(temp, '\0', sizeof(temp)); // Initialize temp buffer

    char c;               // Current char
    size_t index = 0;     // Index of the temp array
    int redirectMode = 0; // 0 for none, 1 for input, 2 for output

    printf(": ");
    flushStreams(); // Flush standard input/output/error streams

    while (c != '\n') {
        c = fgetc(stdin); // Read a character from standard input

        // Skip empty input or comment lines
        if (index == 0 && (c == '\n' || c == '#' || c == ' ')) {
            while (c != '\n') {
                c = fgetc(stdin); // Continue reading until end of line
            }
            return 1; // Input is empty or comment, skip processing
        }

        // Replace $$ with process ID
        if (c == '$' && temp[index - 1] == '$') {
            pid_t pid = getpid(); // Get process ID
            int length = snprintf(NULL, 0, "%ld", (long)pid);
            char c2[20] = ""; // Holds ID of pid

            snprintf(c2, length + 1, "%ld", (long)pid);
            index--; // Go back one position to replace both $'s
            for (int i = 0; i < length; i++) {
                temp[index++] = c2[i]; // Replace $$ with PID
            }
        } else if (c == ' ' || c == '\n') {	
            // Check for input redirection
            if (temp[index - 1] == '<') {
                redirectMode = 1;
            }
            // Check for output redirection
            if (temp[index - 1] == '>') {
                redirectMode = 2;
            }

            temp[index] = '\0'; // Ensure null-termination
            
            // Handle redirection and arguments
            if (redirectMode == 0 && temp[index - 1] != '>' && temp[index - 1] != '<') {
                input->args[input->num_args] = malloc(index + 1);
                strncpy(input->args[input->num_args], temp, index);
                input->args[input->num_args][index] = '\0';
                input->num_args++;
            } else if (redirectMode == 1 && temp[0] != '>' && temp[0] != '<' && temp[0] != '\0') {
                strncpy(input->inputFile, temp, index);
                input->inputFile[index] = '\0';
            } else if (redirectMode == 2 && temp[0] != '>' && temp[0] != '<' && temp[0] != '\0') {
                strncpy(input->outputFile, temp, index);
                input->outputFile[index] = '\0';
            }

            // Reset temp buffer and index for the next token
            memset(temp, '\0', sizeof(temp));
            index = 0;
        } else {
            // Continue building the current token
            temp[index++] = c;
        }
    }
    
    // If the last argument is &, enable background mode
    if (strcmp(input->args[input->num_args - 1], "&") == 0) {
        free(input->args[input->num_args - 1]);
        input->num_args -= 1;
        input->backgroundMode = 1;
    }

    // Null-terminate the arguments array
    input->args[input->num_args] = NULL;

    // Check if the first argument is a comment or empty space
    if (input->args[0][0] == '#' || input->args[0][0] == ' ') {
        return 1;
    }
        
    return 0; // Input parsed successfully
}


// Resets the fields of the UserInput structure to default values
void clearInput(UserInput *input) {
    // Set all elements of args array to NULL
    for (int i = 0; i < 512; i++) {
        input->args[i] = NULL;
    }

    // Reset backgroundMode and num_args
    input->backgroundMode = 0;
    input->num_args = 0;
    
    // Clear inputFile and outputFile arrays
    memset(input->inputFile, '\0', sizeof(char) * 512);
    memset(input->outputFile, '\0', sizeof(char) * 512);
}


// Frees the memory allocated for the arguments in the UserInput structure
void freeUserInput(UserInput *input) {
    // Free memory for each argument
    for (int i = 0; i < input->num_args; ++i) {
        free(input->args[i]);
    }
}


// Function to execute the exit command
void exitCommand(UserInput *input) {
    freeUserInput(input); // Free memory allocated for user input
    sigCtrlC.sa_handler = SIG_DFL; // Restore default signal handler for SIGINT
    sigaction(SIGINT, &sigCtrlC, NULL); // Reset signal action for SIGINT
    killAllChildren(); // Terminate all child processes
    exit(0); // Exit the program
}


// Function to execute the cd command
void CDCommand(UserInput *input) {
    char *dir = input->args[1]; // Get the directory argument from user input
    if (dir == NULL) { // If no directory is specified
        chdir(getenv("HOME")); // Change directory to the home directory
    } else { // If directory is specified
        int directoryCheck = chdir(dir); // Attempt to change directory
        if (directoryCheck == -1) { // If directory change fails
            fprintf(stderr, "directory does not exist \n"); // Print error message
            flushStreams(); // Flush output streams
        }
    }
}


// Function to execute the status command
void statusCommand() {
    // If the child process exited normally
    if (WIFEXITED(globalStatus)) {
        fprintf(stdout, "exit value %d\n", WEXITSTATUS(globalStatus)); // Print exit value
        flushStreams(); // Flush output streams
    }
    // If the child process was terminated by a signal
    else if (WIFSIGNALED(&globalStatus)) {
        fprintf(stdout, "exit value %d\n", WTERMSIG(globalStatus)); // Print signal value
        flushStreams(); // Flush output streams
    }
}


// Function to execute non-built-in commands
void executeNonBuiltInCommand(UserInput *input) {
    // Check if the command is "test -f"
    if (strcmp(input->args[0], "test") == 0 && strcmp(input->args[1], "-f") == 0) {
        // Check if the file exists
        if (access(input->args[2], F_OK) == 0) {
            globalStatus = 0; // Set success status
        } else {
            globalStatus = 1; // Set error status
        }
        return; // Exit function
    }
    
    currentChildPid = fork(); // Create a child process

    sigCtrlZ.sa_handler = SIG_DFL; // Set SIGTSTP signal handler to default
    sigaction(SIGTSTP, &sigCtrlZ, NULL); // Register SIGTSTP signal handler
    switch (currentChildPid) {
        case -1: // Error in forking
            fprintf(stderr, "fork() failed!\n"); // Print error message
            flushStreams(); // Flush output streams
            freeUserInput(input); // Free memory allocated for user input
            exit(1); // Exit the child process
            break;
        case 0: // Child process
            flushStreams(); // Flush output streams
            if (setupRedirection(input) == 1) { // Set up file redirection
                freeUserInput(input); // Free memory allocated for user input
                exit(1); // Exit the child process
            }

            // Execute the command
            execvp(input->args[0], input->args);
            // If execvp returns, it means the command wasn't found
            fprintf(stderr, "%s: no such file or directory\n", input->args[0]); // Print error message
            flushStreams(); // Flush output streams

            freeUserInput(input); // Free memory allocated for user input
            exit(1); // Exit the child process
        default: // Parent process
            // Enter foreground mode
            if (isForeground == 0) {
                sigCtrlZ.sa_handler = enterForegroundMode;
                sigaction(SIGTSTP, &sigCtrlZ, NULL);
            }
            // Exit foreground mode
            else {
                sigCtrlZ.sa_handler = exitForegroundMode;
                sigaction(SIGTSTP, &sigCtrlZ, NULL);
            }

            // Background process handling
            if (input->backgroundMode == 1 && isForeground == 0) {
                sigCtrlC.sa_handler = SIG_IGN; // Ignore SIGINT signal
                sigaction(SIGINT, &sigCtrlC, NULL); // Register SIGINT signal handler

                fprintf(stdout, "background pid is %d\n", currentChildPid); // Print background process ID
                flushStreams(); // Flush output streams

                addChildPid(currentChildPid); // Add child process ID to the list
                waitpid(currentChildPid, &globalStatus, WNOHANG); // Wait for the child process to finish
            } else {
                if (input->backgroundMode == 1) {
                    sigCtrlC.sa_handler = handleTerminateSignal; // Set SIGINT signal handler to handle termination
                    sigaction(SIGINT, &sigCtrlC, NULL); // Register SIGINT signal handler
                }

                int backgroundStatus; // Declare backgroundStatus locally
                waitpid(currentChildPid, &backgroundStatus, 0); // Wait for the child process to finish

                sigCtrlC.sa_handler = SIG_IGN; // Ignore SIGINT signal
                sigaction(SIGINT, &sigCtrlC, NULL); // Register SIGINT signal handler
            }

            // If a child process failed, kill it
            if (WEXITSTATUS(globalStatus) == 1) {
                kill(currentChildPid, SIGINT); // Send SIGINT signal to terminate the child process
            }

            // Checking background child processes before looping
            checkBackgroundChildren();
            break;
    }
}

int main() {
    // Register exit handler
    atexit(killAllChildren);

    UserInput input;

    for (int i = 0; i < 50; i++) {
        childPids[i] = -1; // initializing the array
    }

    // Setting up the signals
    sigemptyset(&sigCtrlZ.sa_mask);
    sigemptyset(&sigCtrlC.sa_mask);

    sigCtrlC.sa_handler = SIG_IGN;
    sigCtrlC.sa_flags = 0;
    sigCtrlZ.sa_handler = enterForegroundMode;
    sigCtrlZ.sa_flags = SA_RESTART;

    // Handles CNTRL C and CNTRL Z
    if (sigaction(SIGINT, &sigCtrlC, NULL) == -1) {
        // error
        fprintf(stderr, "Error with sigaction for ctrl+c\n");
        flushStreams();
    }
    if (sigaction(SIGTSTP, &sigCtrlZ, NULL) == -1) {
        // error
        fprintf(stderr, "Error with sigaction for ctrl+z\n");
        flushStreams();
    }

    while (1) {
        checkBackgroundChildren(); // Check child processes before giving control back to user

        clearInput(&input);

        // Checking to make sure foreground/background is in the correct state
        if (isForeground == 0) {
            sigCtrlZ.sa_handler = enterForegroundMode;
            sigaction(SIGTSTP, &sigCtrlZ, NULL);
        } else {
            sigCtrlZ.sa_handler = exitForegroundMode;
            sigaction(SIGTSTP, &sigCtrlZ, NULL);
        }

        // Getting user input
        int loop = 1;
        while (loop == 1) {
            flushStreams();
            clearInput(&input);

            loop = parseUserInput(&input); // If loop receives an input, clear the memory and continue
            if (loop == 1) {
                freeUserInput(&input);
            }
        }

        // Execute built-in commands
        if (strcmp(input.args[0], "exit") == 0) {
            exitCommand(&input);
        } else if (strcmp(input.args[0], "cd") == 0) {
            CDCommand(&input);
        } else if (strcmp(input.args[0], "status") == 0 || strcmp(input.args[0], "status\n") == 0) {
            statusCommand();
        } else {
            // Handle non-built-in commands
            executeNonBuiltInCommand(&input);
        }

        // Free memory before looping again
        freeUserInput(&input);
    }

    return 0;
}