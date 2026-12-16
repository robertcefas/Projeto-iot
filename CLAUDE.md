
Crie um projeto , que integre (de forma fictícia) um sistema de gerenciamento para uma Casa

 Penso em um sistema de ar-condicionado, luzes, banheira/fucheiro, forno inteligente e cortinas

Ar-condicionado: regula temperatura e controla o sistema em geral
Luzes: Controla qual e a intensidade da luz de cada comodo (vamos adicionar uma luz na garagem que tem sensor que detecta quem chega )
Banheira/chuveiro: Liga e desliga a água e controla a sua temperatura
Forno: Liga, desliga e controla a temperatura
Cortinas: Abrem, fecham e controla um horário para abrirem automática 

O que deve conter: 
Vou te dar um exemplo de um sistema como Granja (ressaltando novamente, é um exemplo)

Lado do Cliente: Um sistema com uma tela de uma das empresas acima, mostrando sinais de sensores, atuadores e outros.

Por exemplo: Na granja, o sistema deve mostrar na tela a temperatura das salas (através de sensores, a luminosidade da galeria etc...), quanto mais intuitivo o sistema melhor, imagine que você vai vender ele por um valor significativo.


Lado IoT: Faça um circuito virtual (Cirkit, Tinkercad ou Wokwi) que teoricamente vão operar os sensores e atuadores (motor, LED, modulos…).

Teoricamente, este circuito IOT descerá se “conversar com seu sistema”, mandando informações do ambiente e recebendo comandos.

Como não temos estrutura para fazer a conexão real entre eles, faça ambos “Aptos para..”, com botões funcionais no sistema Cliente (manda o comando como uma mensagem) e no Circuito IoT, você apenas envia os dados para o Serial monitor (“Temperatura: 35º,” “Luz do galpão acionada ” etc…), na prática não precisa conectar, coloque dados fictícios, o projeto deve está apto para caso for implementar, só fazer algumas adaptações.
