"""The recorded rows as a C table: kind (0 forward, 1 solve, 2 plan) and seven numbers."""
kinds={'Forward':0,'Solve':1,'Accept':2,'Follow':2}
rows=[line.strip().split(',') for line in open('Luke/Reference/Reference.csv')]
rows=[r for r in rows if r[0] in kinds]
width={0:3,1:4,2:7}
print('static const struct { int kind; double in[7]; } rows[] = {')
for r in rows: print('{%d,{%s}},'%(kinds[r[0]],','.join(r[1:1+width[kinds[r[0]]]])))
print('};')
