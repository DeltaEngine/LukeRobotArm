"""One IR file with the named functions and all they call. The cut functions are left to Runtime.c."""
import re,glob,sys
CUT=set('''strict_alloc strict_gc_allocate strict_rc_written strict_rc_written_in strict_gc_written strict_gc_written_in
strict_gc_written_single strict_rc_put strict_rc_dead strict_rc_unshared strict_pin strict_struct_destine
strict_traced strict_traced_checked strict_trace_checked strict_trace strict_constant_blocked strict_cache_claim
strict_testbudget_entered strict_testbudget_left strict_any_error strict_error_report strict_index_error
strict_text_equal strict_text_ptr strict_text_concat strict_number_text strict_list_add strict_list_slice
strict_list_concat_numbers strict_list_unpacked strict_list_get_packed strict_list_restore'''.split())
name=re.compile(r'@("[^"]+"|[\w.$-]+)')
code={};declared={}
for f in sorted(glob.glob(sys.argv[1]+'/*.ll')):
    cur=None
    for line in open(f,encoding='latin1'):
        line=re.sub(r',? !(guid|inline_history|srcloc) !\d+','',line).replace('thread_local ','')
        line=re.sub(r'(load|store) atomic (.*?) (acquire|release), align',r'\1 \2, align',line)
        if line.startswith('define'):
            cur=name.search(line).group(1); code[cur]=[re.sub(r' #\d+','',line)]
        elif line.startswith('declare'): declared[name.search(line).group(1)]=re.sub(r' #\d+','',line)
        elif line.startswith('@') and ' external ' not in line: code[name.match(line).group(1)]=[line]
        elif cur:
            code[cur].append(re.sub(r' #\d+$','',line))
            if line.startswith('}'): cur=None
seen=[];todo=sys.argv[2:]
while todo:
    n=todo.pop()
    if n in seen: continue
    seen.append(n)
    if n in code and n not in CUT:
        body=''.join(code[n]); body=body.split('=',1)[1] if body[0]=='@' else body
        todo+=name.findall(body)
print('target datalayout = "e-m:e-p:32:32-i64:64-n32-S128"\ntarget triple = "riscv32-unknown-elf"')
used=[n for n in seen if n in code and n not in CUT]
for n in used: print(''.join(code[n]))
for n in seen:
    if n not in used:
        if n in declared: print(declared[n],end='')
        else:
            head=''.join(code[n][:1]); print('declare'+head[6:].split('{')[0].rstrip())
print(len(used),'kept',len(seen)-len(used),'declared',file=sys.stderr)
