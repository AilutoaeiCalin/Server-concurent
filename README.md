Server Concurent C

Serverul este o aplicatie care primeste comenzi de la mai multi clienti, le proceseaza si trimite inapoi raspunsul adecvat.
Comenzi acceptate:
-login- Nume 
-get-proc-info: PID   -> aceasta comanda obtine informatii despre un anumit proces ce ruleaza pe sistemul de opeare caracterizat de PID-ul sau
-get-logged-users  -> aceasta comanda obtine informatii despre utilizatorii conectati la sistemul de operare pe care ruleaza serverul
Aceste 2 comenzi functioneaza doar daca utilizatorul este logat prin comanda login
-message-Nume-mesaj  -> aceasta comanda transmite un mesaj catre alt client conectat la server
-logout
-quit
