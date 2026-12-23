gcc main.c sync_list.c -o lab 

./lab mutex 100 5
./lab spin 100 5
./lab rwlock 100 5

./lab mutex 1000 5
./lab spin 1000 5
./lab rwlock 1000 5

./lab mutex 10000 5
./lab spin 10000 5
./lab rwlock 10000 5

./lab mutex 100000 5
./lab spin 100000 5
./lab rwlock 100000 5
