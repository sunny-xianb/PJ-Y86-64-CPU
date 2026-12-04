#include "cpu_common.h"

/* 每个阶段通过 CPU 结构体中的暂存值传递数据。请补全以下六个阶段。 */
void fetch(CPU *cpu)
{
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK) return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);

    if (cpu->icode > I_POPQ) {
        cpu->stat = INS;
        return;
    }

    if (cpu->icode == I_HALT) {
        cpu->stat = HLT;
        return;
    }

    cpu->rA = RNONE;
    cpu->rB = RNONE;
    cpu->valC = 0;

    uint64_t next = cpu->pc + 1;   

    if (cpu->icode == I_RRMOVQ || cpu->icode == I_IRMOVQ ||
        cpu->icode == I_RMMOVQ || cpu->icode == I_MRMOVQ ||
        cpu->icode == I_ALU    || cpu->icode == I_PUSHQ ||
        cpu->icode == I_POPQ) {
        uint64_t regbyte = read_mem(cpu, next, 1);
        if (cpu->stat != AOK) return;
        cpu->rA = (int)(regbyte >> 4);
        cpu->rB = (int)(regbyte & 15);
        next += 1;
    }

    if (cpu->icode == I_IRMOVQ || cpu->icode == I_RMMOVQ ||
        cpu->icode == I_MRMOVQ || cpu->icode == I_JMP ||
        cpu->icode == I_CALL) {
        cpu->valC = read_mem(cpu, next, 8);
        if (cpu->stat != AOK) return;
        next += 8;
    }

    cpu->valP = next;
}

void decode(CPU *cpu)
{
    int srcA = RNONE;
    int srcB = RNONE;

    if (cpu->icode == I_RRMOVQ || cpu->icode == I_RMMOVQ ||
        cpu->icode == I_MRMOVQ || cpu->icode == I_ALU ||
        cpu->icode == I_IRMOVQ) {
        srcA = cpu->rA;
    } else if (cpu->icode == I_PUSHQ) {
        srcA = cpu->rA;
        } else if (cpu->icode == I_POPQ || cpu->icode == I_RET) {
        srcA = RSP;          /* popq 弹栈、ret 取返回地址，地址都来自栈指针 */
    }

    if (cpu->icode == I_RMMOVQ || cpu->icode == I_MRMOVQ ||
        cpu->icode == I_ALU) {
        srcB = cpu->rB;
    } else if (cpu->icode == I_PUSHQ || cpu->icode == I_POPQ ||
               cpu->icode == I_CALL  || cpu->icode == I_RET) {
        srcB = RSP;          /* 栈操作 / 调用 / 返回 隐式使用栈指针 */
    }

    cpu->valA = (srcA == RNONE) ? 0 : cpu->reg[srcA];
    cpu->valB = (srcB == RNONE) ? 0 : cpu->reg[srcB];
}

void execute(CPU *cpu)
{
    cpu->valE = 0;
    cpu->cnd = 0;

    switch (cpu->icode) {
    case I_RRMOVQ:                             
        cpu->valE = cpu->valA + 0;
        cpu->cnd = check_cond(cpu, cpu->ifun);  
        break;

    case I_IRMOVQ:                             
        cpu->valE = cpu->valC + 0;
        break;

    case I_RMMOVQ:                              /* rmmovq：计算内存有效地址 */
    case I_MRMOVQ:                              /* mrmovq：计算内存有效地址 */
        cpu->valE = cpu->valB + cpu->valC;
        break;

    case I_ALU: {                               /* OPq：add/sub/and/xor 并更新条件码 */
        uint64_t a = cpu->valA;
        uint64_t b = cpu->valB;
        uint64_t result = 0;

        switch (cpu->ifun) {
        case 0: result = b + a; break;         
        case 1: result = b - a; break;          
        case 2: result = b & a; break;          
        case 3: result = b ^ a; break;         
        default: result = 0; break;
        }
        cpu->valE = result;

        cpu->zf = (result == 0);
        cpu->sf = (int)((result >> 63) & 1);

        int signA = (int)((a >> 63) & 1);
        int signB = (int)((b >> 63) & 1);
        int signR = (int)((result >> 63) & 1);

        if (cpu->ifun == 0) {                   /* addq 溢出：两操作数同号，结果异号 */
            cpu->of = (signA == signB) && (signR != signA);
        } else if (cpu->ifun == 1) {            
            cpu->of = (signA != signB) && (signR != signB);
        } else {                                
            cpu->of = 0;
        }
        break;
    }

    case I_JMP:                                 
        cpu->cnd = check_cond(cpu, cpu->ifun);
        break;

    case I_CALL:                                
    case I_PUSHQ:
        cpu->valE = cpu->valB - 8;
        break;

    case I_RET:                                 /* ret / popq：栈指针加 8 */
    case I_POPQ:
        cpu->valE = cpu->valB + 8;
        break;

    default:                                    /* halt / nop 等不产生结果 */
        break;
    }
}

void memory_stage(CPU *cpu)
{
    /* 默认没有内存读出的值 */
    cpu->valM = 0;

    switch (cpu->icode) {
    case I_RMMOVQ:                              /* rmmovq：把 valA 写入内存[valE] */
        write_mem(cpu, cpu->valE, 8, cpu->valA);
        break;

    case I_MRMOVQ:                             
        cpu->valM = read_mem(cpu, cpu->valE, 8);
        break;

    case I_PUSHQ:                               
        write_mem(cpu, cpu->valE, 8, cpu->valA);
        break;

    case I_POPQ:                               
        cpu->valM = read_mem(cpu, cpu->valA, 8);
        break;

    case I_CALL:                                /* call：把返回地址 valP 压栈 */
        write_mem(cpu, cpu->valE, 8, cpu->valP);
        break;

    case I_RET:                                 /* ret：从 valA(栈顶地址)取出返回地址到 valM */
        cpu->valM = read_mem(cpu, cpu->valA, 8);
        break;

    default:                                     /* halt / nop / OPq / 传送类等不访存 */
        break;
    }
}

void write_back(CPU *cpu)
{
    /* 1. 按指令选出两个写回目标寄存器，默认都不写 */
    int dstE = RNONE;
    int dstM = RNONE;

    switch (cpu->icode) {
    case I_RRMOVQ:                              /* rrmovq / cmov：条件成立时才写到 rB */
        if (cpu->cnd) dstE = cpu->rB;
        break;

    case I_IRMOVQ:                             
    case I_ALU:                                
        dstE = cpu->rB;
        break;

    case I_PUSHQ:                               /* pushq / popq / call / ret 都更新栈指针 */
    case I_POPQ:
    case I_CALL:
    case I_RET:
        dstE = RSP;
        break;

    default:                                     /* halt / nop / 跳转 / 访存类无写回 */
        break;
    }

    if (cpu->icode == I_MRMOVQ) {               /* mrmovq：读出的值写到 rA */
        dstM = cpu->rA;
    } else if (cpu->icode == I_POPQ) {          /* popq：弹栈值写到 rA */
        dstM = cpu->rA;
    }

    if (dstE != RNONE) cpu->reg[dstE] = cpu->valE;
    if (dstM != RNONE) cpu->reg[dstM] = cpu->valM;
}

void update_pc(CPU *cpu)
{
    switch (cpu->icode) {
    case I_CALL:                                /* call：跳到目标地址 */
        cpu->pc = cpu->valC;
        break;

    case I_JMP:                                 /* jmp / jXX：条件成立跳 valC，否则顺延 valP */
        cpu->pc = cpu->cnd ? cpu->valC : cpu->valP;
        break;

    case I_RET:                                 
        cpu->pc = cpu->valM;
        break;

    default:                                    
        cpu->pc = cpu->valP;
        break;
    }
}
