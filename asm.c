#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct Instruction{
    char* mnemonic;
    int opcode;
    int operand;
} Instruction;

Instruction instr_table[] = {
    {"data", -1, 1},  /* come back to this */
    {"ldc", 0, 1},
    {"adc", 1, 1},
    {"ldl", 2, 1},
    {"stl", 3, 1},
    {"ldnl", 4, 1},
    {"stnl", 5, 1},
    {"add", 6, 0},
    {"sub", 7, 0},
    {"shl", 8, 0},
    {"shr", 9, 0},
    {"adj", 10, 1},
    {"a2sp", 11, 0},
    {"sp2a", 12, 0},
    {"call", 13, 1},
    {"return", 14, 0},
    {"brz", 15, 1},
    {"brlz", 16, 1},
    {"br", 17, 1},
    {"HALT", 18, 0},
    {"SET", -2, 1}  /* come back to this */
};

#define NUM_INSTRUCTIONS (sizeof(instr_table)/sizeof(instr_table[0]))
#define MAX_LABELS 100      /* can face error*/
#define MAX_LABEL_LENGTH 50    /* might face error / not worth changing */

typedef struct Symbol{
    char name[MAX_LABEL_LENGTH];
    int address;
} Symbol;

Symbol symbol_table[MAX_LABELS];  /* labels */
int symbol_count = 0;
int error_count = 0;

void add_symbol(char* name, int address, int line_num) {
    int i;

    for (i = 0; i < symbol_count; i++) {
        if (strcmp(symbol_table[i].name, name) == 0) {
            printf("Error on line %d: Duplicate label name (%s) found!\n", line_num, name);
            error_count++;
            return;
        }
    }

    strcpy(symbol_table[symbol_count].name, name);
    symbol_table[symbol_count].address = address;
    symbol_count++;
}

int get_operand_value(char *op_string, int current_pc, int opcode, int line_num) {
    char *endptr;
    long val;
    int i;

    val = strtol(op_string, &endptr, 0);
    if (*endptr == '\0') {
        return (int)val;
    }

    if (isdigit((unsigned char)op_string[0]) || op_string[0] == '-' || op_string[0] == '+') {
        printf("Error on line %d: Not a valid number (%s) at PC (%08X)\n", line_num, op_string, current_pc);
        error_count++;
        return 0; 
    }

    for (i = 0; i < symbol_count; i++) {
        if (strcmp(symbol_table[i].name, op_string) == 0) {
            if (opcode == 13 || opcode == 15 || opcode == 16 || opcode == 17) {
                return symbol_table[i].address - (current_pc + 1);
            }
            return symbol_table[i].address;
        }
    }

    printf("Error on line %d: Undefined label (%s) at PC (%08X)\n", line_num, op_string, current_pc);
    error_count++;
    return 0;
}

void assemble_pass(const char *in_filename, const char *obj_filename, const char *lst_filename, int pass_num) {
    FILE *in_file;
    FILE *obj_file = NULL;
    FILE *lst_file = NULL;
    char line[256];
    int pc = 0;
    int line_number = 0;

    in_file = fopen(in_filename, "r");
    if (in_file == NULL) {
        printf("Error: Could not open %s\n", in_filename);
        error_count++;
        return;
    }

    if (pass_num == 2) {
        obj_file = fopen(obj_filename, "wb");
        lst_file = fopen(lst_filename, "w");
        if (obj_file == NULL || lst_file == NULL) {
            printf("Error: Could not create output files.\n");
            fclose(in_file);
            if (obj_file) fclose(obj_file);
            if (lst_file) fclose(lst_file);
            error_count++;
            return;
        }
    }

    
    while (fgets(line, sizeof(line), in_file)) {
        char *comment;
        char *token;
        char *token_operand = NULL;
        char last_label[MAX_LABEL_LENGTH];
        int i;
        int found_instr = 0;
        int opcode = -1;
        int has_operand = 0;

        last_label[0] = '\0';

        line_number++;

        comment = strchr(line, ';');
        if (comment != NULL) {
            *comment = '\0';
        }

        token = strtok(line, " \t\n");
        if (token == NULL) {
            continue; 
        }

        /* 1. LABEL HANDLING */
        if (token[strlen(token) - 1] == ':') {
            token[strlen(token) - 1] = '\0';

            strcpy(last_label, token);
            
            /* ONLY add symbols to the table during Pass 1 */
            if (pass_num == 1) {
                int is_valid_label = 1;
                int k;

                /* Rule 1: Must begin with a letter */
                if (!isalpha((unsigned char)token[0])) {
                    is_valid_label = 0;
                } 
                else {
                    /* Rule 2: The rest of the string must be alphanumeric */
                    for (k = 1; token[k] != '\0'; k++) {
                        if (!isalnum((unsigned char)token[k])) {
                            is_valid_label = 0;
                            break; /* Stop checking as soon as we find a bad char */
                        }
                    }
                }

                if (!is_valid_label) {
                    printf("Error on line %d: Bogus label name '%s' at PC %08X (Must be alphanumeric starting with a letter)\n", line_number, token, pc);
                    error_count++;
                } 
                else {
                    add_symbol(token, pc, line_number);
                }
            }
            
            token = strtok(NULL, " \t\n");
            if (token == NULL) {
                continue; /* Line was just a label, move to next line */
            }
        }

        /* 2. INSTRUCTION LOOKUP */
        for (i = 0; i < NUM_INSTRUCTIONS; i++) {
            if (strcmp(instr_table[i].mnemonic, token) == 0) {
                opcode = instr_table[i].opcode;
                has_operand = instr_table[i].operand;
                found_instr = 1;
                break;
            }
        }

        if (!found_instr) {
            /* We only want to report unknown instructions once, during Pass 1 */
            if (pass_num == 1) {
                printf("Error on line %d: Unknown instruction '%s' at PC %08X\n", line_number, token, pc);
                error_count++;
            }
            continue; 
        }

        /* PASS 1 SET IMPLEMENTATION */
        if (pass_num == 1 && opcode == -2) {
            if (last_label[0] == '\0') {
                printf("Error on line %d: SET instruction used without a label at PC %08X\n", line_number, pc);
                error_count++;
            } else {
                /* Grab the value they want to set */
                token = strtok(NULL, " \t\n");
                if (token != NULL) {
                    /* Convert it to an integer */
                    int set_val = (int)strtol(token, NULL, 0);
                    int j;
                    
                    /* Find the label we just added to the symbol table and overwrite its address */
                    for (j = 0; j < symbol_count; j++) {
                        if (strcmp(symbol_table[j].name, last_label) == 0) {
                            symbol_table[j].address = set_val;
                            break;
                        }
                    }
                } else {
                    printf("Error on line %d: Missing operand for SET at PC %08X\n", line_number, pc);
                    error_count++;
                }
            }
            continue; /* Move to the next line of the file */
        }

        /* 3. CODE GENERATION (PASS 2 EXCLUSIVE) */
        /* Skip code generation if it's the SET pseudo-instruction (opcode -2) */
        if (pass_num == 2 && opcode != -2) {
            int operand_value = 0;
            int machine_code = 0;

            if (has_operand) {
                token = strtok(NULL, " \t\n");
                if (token == NULL) {
                    printf("Error on line %d: Missing operand for '%s' at PC %08X\n", line_number, instr_table[i].mnemonic, pc);
                    error_count++;
                    continue;
                }

                /* NEW: Save the operand string before getting its numeric value */
                token_operand = token;

                /* get_operand_value handles undefined label errors and catches bad numbers */
                operand_value = get_operand_value(token, pc, opcode, line_number); 
                
                /* Check for extra text on the line */
                token = strtok(NULL, " \t\n");
                if (token != NULL && token[0] != ';') {
                    printf("Error on line %d: Extra text '%s' on end of line at PC %08X\n", line_number, token, pc);
                    error_count++;
                }
            } else {
                /* Instruction has no operand, make sure user didn't provide one */
                token = strtok(NULL, " \t\n");
                if (token != NULL && token[0] != ';') {
                    printf("Error on line %d: Unexpected operand '%s' for instruction '%s' at PC %08X\n", line_number, token, instr_table[i].mnemonic, pc);
                    error_count++;
                }
            }

            /* Build the 32-bit machine code */
            if (opcode == -1) {
                machine_code = operand_value; /* 'data' instruction */
            } else {
                machine_code = ((operand_value & 0xFFFFFF) << 8) | (opcode & 0xFF);
            }

            /* Write to files */
            fwrite(&machine_code, sizeof(int), 1, obj_file);
            /* --- NEW: ADVANCED LISTING FILE OUTPUT --- */
            if (has_operand) {
                /* If it is a branch instruction (call, brz, brlz, br) */
                if (opcode == 13 || opcode == 15 || opcode == 16 || opcode == 17) {
                    
                    /* Calculate the absolute target address of the branch */
                    int target_address = pc + 1 + operand_value;
                    char *found_label = NULL;
                    int j;
                    
                    /* Reverse-lookup: Does a label exist at this target address? */
                    for (j = 0; j < symbol_count; j++) {
                        if (symbol_table[j].address == target_address) {
                            found_label = symbol_table[j].name;
                            break;
                        }
                    }
                    
                    /* If we found a label, print it! Otherwise print the raw offset number. */
                    if (found_label != NULL) {
                        fprintf(lst_file, "%08X %08X %s %s\n", pc, machine_code, instr_table[i].mnemonic, found_label);
                    } else {
                        fprintf(lst_file, "%08X %08X %s %d\n", pc, machine_code, instr_table[i].mnemonic, operand_value);
                    }
                } else {
                    /* Non-branch instruction (like "ldc 5" or "data 0"). Just print the original text. */
                    fprintf(lst_file, "%08X %08X %s %s\n", pc, machine_code, instr_table[i].mnemonic, token_operand);
                }
            } else {
                /* Instruction with no operand (like "add" or "HALT") */
                fprintf(lst_file, "%08X %08X %s\n", pc, machine_code, instr_table[i].mnemonic);
            }
        }

        /* 4. INCREMENT PC */
        /* We do this in both passes, but ignore the SET instruction */
        if (opcode != -2) {
            pc++;
        }
    }

    fclose(in_file);
    if (pass_num == 2) {
        fclose(obj_file);
        fclose(lst_file);
    }
}


int main(int argc, char *argv[]) {
    char asm_file[256];
    char obj_file[256];
    char lst_file[256];
    char *dot;

    /* 1. Check if the user actually provided a filename */
    if (argc != 2) {
        printf("Usage: %s <filename.asm>\n", argv[0]);
        return 1; /* Exit with error */
    }

    /* 2. Copy the input filename from the command line */
    strcpy(asm_file, argv[1]);
    strcpy(obj_file, argv[1]);
    strcpy(lst_file, argv[1]);

    /* 3. Clever string manipulation to change the extensions */
    /* strrchr finds the LAST occurrence of the '.' character */
    dot = strrchr(obj_file, '.');
    if (dot != NULL) {
        strcpy(dot, ".obj"); /* Overwrite ".asm" with ".obj" */
    } else {
        strcat(obj_file, ".obj"); /* If there was no extension, just append it */
    }

    dot = strrchr(lst_file, '.');
    if (dot != NULL) {
        strcpy(dot, ".lst"); /* Overwrite ".asm" with ".lst" */
    } else {
        strcat(lst_file, ".lst");
    }

    /* 4. Run the passes with our dynamic filenames! */
    printf("Assembling %s...\n", asm_file);
    
    printf("Starting Pass 1...\n");
    assemble_pass(asm_file, obj_file, lst_file, 1);

    if (error_count > 0) {
        printf("Assembly aborted: %d error(s) found during Pass 1.\n", error_count);
        return 1;
    }

    printf("Starting Pass 2...\n");
    assemble_pass(asm_file, obj_file, lst_file, 2);

    if (error_count > 0) {
        printf("Assembly failed: %d error(s) found during Pass 2.\n", error_count);
        remove(obj_file);
        remove(lst_file);
        printf("Corrupted output files deleted.\n");
        return 1;
    }

    printf("Assembly successful! Zero errors.\n");
    printf("Generated: %s and %s\n", obj_file, lst_file);
    
    return 0;
}