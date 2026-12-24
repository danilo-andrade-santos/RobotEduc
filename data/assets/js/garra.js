// ===================================================================
// garra.html (supervisório): mostra se o braço robótico está operando ou parado.
//   Operando -> "Operando" em cor normal e "Parado" meio transparente
//   Parado   -> "Parado" em cor normal e "Operando" meio transparente
// Sem comunicação com o ESP32 -> os dois ficam meio transparentes.
// ===================================================================
document.addEventListener("DOMContentLoaded", () => {

    const caixaOperando = document.getElementById("operando");
    const caixaParado = document.getElementById("parado");

    const OPACIDADE_ATIVO = "1";
    const OPACIDADE_INATIVO = "0.25";

    [caixaOperando, caixaParado].forEach(el => {
        if (el) el.style.transition = "opacity 0.3s";
    });

    function mostrarEstado(operando) {
        if (caixaOperando) caixaOperando.style.opacity = operando === true ? OPACIDADE_ATIVO : OPACIDADE_INATIVO;
        if (caixaParado) caixaParado.style.opacity = operando === false ? OPACIDADE_ATIVO : OPACIDADE_INATIVO;
    }

    function atualizarEstado() {
        if (document.hidden) return;   // aba em segundo plano: não consulta o ESP32

        fetch('/status-braco')
            .then(res => res.json())
            .then(d => mostrarEstado(d.operando === true))
            .catch(() => mostrarEstado(null));   // sem resposta: os dois ficam apagados
    }

    mostrarEstado(null);   // até a primeira resposta
    atualizarEstado();
    setInterval(atualizarEstado, 1000);
});
