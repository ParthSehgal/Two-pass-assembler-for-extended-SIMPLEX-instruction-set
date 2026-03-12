#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Define the physical limits of our virtual machine */
#define MEMORY_SIZE 4096
/* --- CPU ARCHITECTURE STATE --- */
int memory[MEMORY_SIZE];
int A = 0;  /* Accumulator */
int B = 0;  /* Secondary Register */
int PC = 0; /* Program Counter */
int SP = 0; /* Stack Pointer */

/* --- STRICT C89 FUNCTION PROTOTYPES --- */
/* -Wstrict-prototypes requires explicitly putting 'void' if there are no args */
void print_usage(void);
void load_program(const char *filename);
void execute_program(const char *log_filename);
void dump_memory(FILE *log_file);

/* --- IMPLEMENTATIONS --- */

void print_usage(void) {
    printf("Usage: ./emu <filename.obj>\n");
}

void load_program(const char *filename) {
    FILE *file;
    int instruction;
    int i = 0;

    /* Open in "rb" (Read Binary) mode */
    file = fopen(filename, "rb");
    if (file == NULL) {
        printf("Error: Could not open object file '%s'\n", filename);
        exit(1); /* Immediately halt the emulator if the file is missing */
    }

    /* fread reads exactly sizeof(int) bytes (4 bytes) at a time.
       It returns 1 if it successfully read one chunk. */
    while (fread(&instruction, sizeof(int), 1, file) == 1) {
        /* Errant Program Detection: Prevent Buffer Overflow */
        if (i >= MEMORY_SIZE) {
            printf("Error: Program size exceeds virtual memory capacity (%d words).\n", MEMORY_SIZE);
            fclose(file);
            exit(1);
        }
        
        memory[i] = instruction;
        i++;
    }

    fclose(file);
    printf("Successfully loaded %d words into memory.\n", i);
}

void dump_memory(FILE *log_file) {
    int i;
    
    fprintf(log_file, "\n--- FINAL CPU STATE ---\n");
    fprintf(log_file, "PC: %08X\n", PC);
    fprintf(log_file, "SP: %08X\n", SP);
    fprintf(log_file, "A:  %08X\n", A);
    fprintf(log_file, "B:  %08X\n", B);
    
    fprintf(log_file, "\n--- NON-ZERO MEMORY DUMP ---\n");
    for (i = 0; i < MEMORY_SIZE; i++) {
        if (memory[i] != 0) {
            /* Prints the memory address and the 32-bit hex value stored there */
            fprintf(log_file, "[%04X] : %08X\n", i, memory[i]); 
        }
    }
}

void execute_program(const char *log_filename) {
    FILE *log_file;
    int is_running = 1;
    int instruction, opcode, operand;
    int cycle_count = 0;

    log_file = fopen(log_filename, "w");
    if (log_file == NULL) {
        printf("Error: Could not create log file %s\n", log_filename);
        return;
    }

    printf("Executing program. Outputting trace to %s...\n", log_filename);

    /* The CPU Clock Loop */
    while (is_running) {
        /* Errant Program Trap: PC out of bounds */
        if (PC < 0 || PC >= MEMORY_SIZE) {
            printf("Hardware Error: PC out of bounds (%08X). Halting.\n", PC);
            fprintf(log_file, "Hardware Error: PC out of bounds (%08X). Halting.\n", PC);
            break;
        }

        /* 1. FETCH */
        instruction = memory[PC];
        
        /* Trace execution to log file BEFORE incrementing PC */
        fprintf(log_file, "PC=%08X | SP=%08X | A=%08X | B=%08X | Instr=%08X\n", PC, SP, A, B, instruction);
        
        PC++;

        /* 2. DECODE */
        opcode = instruction & 0xFF;
        operand = instruction >> 8;

        /* Sign-extend the 24-bit operand to 32 bits for negative numbers */
        if (operand & 0x00800000) {
            operand |= 0xFF000000;
        } else {
            operand &= 0x00FFFFFF;
        }

        /* 3. EXECUTE */
        switch (opcode) {
            case 0:  /* ldc */
                B = A; A = operand; break;
            case 1:  /* adc */
                A = A + operand; break;
            case 2:  /* ldl */
                if (SP + operand < 0 || SP + operand >= MEMORY_SIZE) {
                    printf("Segfault: ldl out of bounds\n"); is_running = 0; 
                } else {
                    B = A; A = memory[SP + operand]; 
                }
                break;
            case 3:  /* stl */
                if (SP + operand < 0 || SP + operand >= MEMORY_SIZE) {
                    printf("Segfault: stl out of bounds\n"); is_running = 0; 
                } else {
                    memory[SP + operand] = A; A = B; 
                }
                break;
            case 4:  /* ldnl */
                if (A + operand < 0 || A + operand >= MEMORY_SIZE) {
                    printf("Segfault: ldnl out of bounds\n"); is_running = 0; 
                } else {
                    A = memory[A + operand]; 
                }
                break;
            case 5:  /* stnl */
                if (A + operand < 0 || A + operand >= MEMORY_SIZE) {
                    printf("Segfault: stnl out of bounds\n"); is_running = 0; 
                } else {
                    memory[A + operand] = B; 
                }
                break;
            case 6:  /* add */
                A = B + A; break;
            case 7:  /* sub */
                A = B - A; break;
            case 8:  /* shl */
                A = B << A; break;
            case 9:  /* shr */
                A = B >> A; break;
            case 10: /* adj */
                SP = SP + operand; break;
            case 11: /* a2sp */
                SP = A; A = B; break;
            case 12: /* sp2a */
                B = A; A = SP; break;
            case 13: /* call */
                B = A; A = PC; PC = PC + operand; break;
            case 14: /* return */
                PC = A; A = B; break;
            case 15: /* brz */
                if (A == 0) {
                    PC = PC + operand; 
                }
                break;
            case 16: /* brlz */
                if (A < 0) {
                    PC = PC + operand; 
                }
                break;
            case 17: /* br */
                PC = PC + operand; break;
            case 18: /* HALT */
                is_running = 0; break;
            
            /* Errant Program Trap: Invalid Opcode */
            default:
                printf("Hardware Error: Invalid Opcode %02X at PC %08X\n", opcode, PC - 1);
                fprintf(log_file, "Hardware Error: Invalid Opcode %02X at PC %08X\n", opcode, PC - 1);
                is_running = 0; 
                break;
        }
        
        /* Errant Program Trap: Infinite Loop Guard */
        cycle_count++;
        if (cycle_count > 10000000) {
            printf("Hardware Error: Infinite loop detected (Exceeded 10M cycles). Halting.\n");
            fprintf(log_file, "Hardware Error: Infinite loop detected. Halting.\n");
            break;
        }
    }

    printf("Execution complete. CPU ran for %d cycles.\n", cycle_count);
    
    /* When HALT is hit, dump the memory to the file */
    dump_memory(log_file);
    fclose(log_file);
}

int main(int argc, char *argv[]) {
    char obj_file[256];
    char log_file[256];
    char *dot;

    if (argc != 2) {
        print_usage();
        return 1;
    }

    /* Set up file strings (using const-safe copying) */
    strncpy(obj_file, argv[1], 255);
    obj_file[255] = '\0';
    
    strncpy(log_file, argv[1], 255);
    log_file[255] = '\0';

    /* Swap extension to .log for the output file */
    dot = strrchr(log_file, '.');
    if (dot != NULL) {
        strcpy(dot, ".log");
    } else {
        strcat(log_file, ".log");
    }

    /* Zero out the RAM before booting up */
    memset(memory, 0, sizeof(memory));

    /* Boot sequence */
    load_program(obj_file);
    execute_program(log_file);

    return 0;
}