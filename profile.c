#include "profile.h"

#include <string.h>

static const char *Q[] = {
  "Gdy uczysz się nowego słowa, najłatwiej zostaje Ci w głowie, gdy:",
  "W wolnej chwili najchętniej:",
  "Łatwiej zapamiętujesz listę, gdy:",
  "Przy nauce najbardziej pomaga Ci:",
  "Gdy coś jest trudne, zwykle:",
  "Dobrze czujesz się przy zadaniu, które wymaga:",
  "W grupie zwykle:",
  "Nowe słowo z książki najlepiej sprawdzisz, gdy:"
};

static const char *C[8][4] = {
  {
    "zapiszesz je w zdaniu albo własnymi słowami",
    "porównasz je z podobnymi i znajdziesz różnicę",
    "zobaczysz je w stałym miejscu na stronie",
    "powtórzysz je rytmicznie albo ułożysz w kolejność"
  },
  {
    "czytasz, piszesz albo opowiadasz",
    "rozwiązujesz zagadkę albo układasz plan",
    "rysujesz, składasz albo orientujesz się w przestrzeni",
    "ruszasz się, majsterkujesz albo działasz rękami"
  },
  {
    "nazwiesz elementy po kolei",
    "znajdziesz zasadę, wyjątek albo ukryty porządek",
    "rozłożysz ją jak mapę albo schemat",
    "pogrupujesz według rodzaju, cech albo zastosowania"
  },
  {
    "rozmowa i wspólne sprawdzanie",
    "cisza, własny plan i ocena postępu",
    "dźwięk, rytm albo powtarzanie na głos w myślach",
    "obserwowanie szczegółów i różnic między rzeczami"
  },
  {
    "tłumaczysz to własnymi słowami",
    "rozkładasz problem na kroki",
    "szukasz obrazu, układu albo schematu",
    "próbujesz od razu w praktyce"
  },
  {
    "doboru słów i odcieni znaczenia",
    "logicznego wyboru i eliminacji",
    "zapamiętania układu albo miejsca",
    "wyczucia rytmu, ruchu albo kolejności"
  },
  {
    "słuchasz innych i dopowiadasz",
    "pilnujesz sensu, celu i planu",
    "zauważasz, kto gdzie jest i jak coś wygląda",
    "wolisz najpierw sprawdzić sam, co już umiesz"
  },
  {
    "użyjesz go w nowym zdaniu",
    "odróżnisz je od słów o podobnym znaczeniu",
    "wskażesz je w tekście po samym układzie strony",
    "przypomnisz sobie, z czym w świecie albo w scenie się łączy"
  }
};

static const int SCORE[8][4][2] = {
  { {MI_LING, MI_INTRA}, {MI_LOGIC, MI_LING}, {MI_SPATIAL, MI_NAT}, {MI_MUSIC, MI_BODY} },
  { {MI_LING, MI_INTER}, {MI_LOGIC, MI_INTRA}, {MI_SPATIAL, MI_BODY}, {MI_BODY, MI_NAT} },
  { {MI_LING, MI_MUSIC}, {MI_LOGIC, MI_NAT}, {MI_SPATIAL, MI_LOGIC}, {MI_NAT, MI_LOGIC} },
  { {MI_INTER, MI_LING}, {MI_INTRA, MI_LOGIC}, {MI_MUSIC, MI_BODY}, {MI_NAT, MI_SPATIAL} },
  { {MI_LING, MI_INTRA}, {MI_LOGIC, MI_INTRA}, {MI_SPATIAL, MI_NAT}, {MI_BODY, MI_INTER} },
  { {MI_LING, MI_INTER}, {MI_LOGIC, MI_NAT}, {MI_SPATIAL, MI_INTRA}, {MI_MUSIC, MI_BODY} },
  { {MI_INTER, MI_LING}, {MI_LOGIC, MI_INTER}, {MI_SPATIAL, MI_NAT}, {MI_INTRA, MI_LOGIC} },
  { {MI_LING, MI_BODY}, {MI_LOGIC, MI_LING}, {MI_SPATIAL, MI_NAT}, {MI_NAT, MI_SPATIAL} }
};

void profile_reset(LearnerProfile *p) {
  if (!p) return;
  memset(p, 0, sizeof(*p));
  p->primary = MI_LING;
  p->secondary = MI_LOGIC;
}

void profile_add(LearnerProfile *p, int type, int points) {
  if (!p || type < 0 || type >= MI_COUNT) return;
  p->score[type] += points;
}

void profile_finish(LearnerProfile *p) {
  if (!p) return;
  int best = 0, second = 1;
  if (p->score[second] > p->score[best]) {
    best = 1;
    second = 0;
  }
  for (int i = 2; i < MI_COUNT; i++) {
    if (p->score[i] > p->score[best]) {
      second = best;
      best = i;
    } else if (p->score[i] > p->score[second]) {
      second = i;
    }
  }
  p->primary = best;
  p->secondary = second;
  p->done = 1;
}

int profile_question_count(void) { return 8; }

const char *profile_intro(void) {
  return "Kilka sytuacji i krótkich zadań pomoże zasugerować, jaki sposób nauki jest Ci bliższy. Nie musisz znać swojego typu. To prosta ankieta, nie badanie.";
}

const char *profile_question(int q) {
  if (q < 0 || q >= 8) return "";
  return Q[q];
}

const char *profile_choice(int q, int c) {
  if (q < 0 || q >= 8 || c < 0 || c >= 4) return "";
  return C[q][c];
}

void profile_apply_choice(LearnerProfile *p, int q, int c) {
  if (!p || q < 0 || q >= 8 || c < 0 || c >= 4) return;
  profile_add(p, SCORE[q][c][0], 3);
  profile_add(p, SCORE[q][c][1], 1);
}

const char *profile_name(int type) {
  static const char *names[MI_COUNT] = {
    "językowa",
    "logiczno-matematyczna",
    "wizualno-przestrzenna",
    "muzyczna",
    "ruchowa",
    "interpersonalna",
    "intrapersonalna",
    "przyrodnicza"
  };
  if (type < 0 || type >= MI_COUNT) return names[0];
  return names[type];
}

const char *profile_blurb(int type) {
  static const char *text[MI_COUNT] = {
    "Inteligencja językowa to łatwość pracy ze słowem: czytanie, nazywanie, układanie zdań i wyczuwanie odcieni znaczenia.",
    "Inteligencja logiczno-matematyczna to szukanie zasad, różnic, wyjątków i kolejnych kroków. Słowo zostaje, gdy widać jego miejsce w układzie.",
    "Inteligencja wizualno-przestrzenna to pamięć obrazu, układu i miejsca. Łatwiej wraca to, co miało kształt, pozycję albo stały punkt na stronie.",
    "Inteligencja muzyczna to wrażliwość na rytm, akcent i powtarzalny wzór. Na czytniku nie ma dźwięku, więc ćwiczymy rytm sylab i kolejność.",
    "Inteligencja ruchowa to uczenie się przez działanie i kolejność ruchów. Na czytniku oznacza to tapnięcia, układanie i odtwarzanie sekwencji.",
    "Inteligencja interpersonalna to uczenie się przez sytuację, intencję i reakcję drugiej osoby. Słowo zostaje, gdy widać, po co ktoś go użył.",
    "Inteligencja intrapersonalna to nauka we własnym tempie: samoocena, powrót do luk i spokojne sprawdzanie, co już jest pewne.",
    "Inteligencja przyrodnicza to grupowanie, porównywanie cech i wyłapywanie, co do czego należy. Słowo zostaje przez klasyfikację i kontrast."
  };
  if (type < 0 || type >= MI_COUNT) return text[0];
  return text[type];
}

const char *profile_learn(int type) {
  static const char *text[MI_COUNT] = {
    "Najlepiej działa kontakt z tekstem: zdanie z książki, własne zdanie i szybkie nazwanie znaczenia. Pomaga też powiedzenie słowa w myśli pełnym zdaniem, a nie samą listą.",
    "Najlepiej działa porządek: pary, kontrasty, eliminacja i pytanie, czym to słowo różni się od sąsiedniego. Warto najpierw zobaczyć całą paczkę, potem mieszać kolejność.",
    "Najlepiej działa stały układ: słowo ma miejsce na karcie, w siatce albo w zdaniu. Wracaj do tego miejsca pamięcią, zanim spojrzysz na tłumaczenie.",
    "Najlepiej działa wzór: liczba sylab, akcent i powtarzalna kolejność. Czytaj słowo w myśli z rytmem zdania, potem odtwórz je bez podpowiedzi.",
    "Najlepiej działa ruch: ułóż słowo z części, odtwórz kolejność, tapnij odpowiedź. Krótka sekwencja działań zostaje lepiej niż bierne czytanie karty.",
    "Najlepiej działa scena: kto mówi, do kogo i po co. Wybieraj słowo tak, jakbyś odpowiadał w tej sytuacji z książki.",
    "Najlepiej działa własny rytm: najpierw zapoznanie, potem sprawdzian bez podglądania, na końcu krótka ocena, które słowa wracają, a które jeszcze uciekają.",
    "Najlepiej działa grupowanie: które słowa należą do jednej sceny, które znaczą coś bliskiego, a które odstają. Kontrast utrwala lepiej niż izolowana definicja."
  };
  if (type < 0 || type >= MI_COUNT) return text[0];
  return text[type];
}

const char *profile_tips(int type) {
  static const char *text[MI_COUNT] = {
    "Wskazówki: czytaj zdanie z książki do końca; zasłoń tłumaczenie i nazwij znaczenie sam; po paczce ułóż jedno własne zdanie z dwoma nowymi słowami; wracaj do słów, które mylą Ci się znaczeniem.",
    "Wskazówki: porównuj pary z tej samej paczki; przy luce najpierw odrzuć dwa słowa, które na pewno nie pasują; jeśli pomylisz słowo, sprawdź regułę albo różnicę, a nie tylko poprawną odpowiedź.",
    "Wskazówki: zapamiętuj, gdzie słowo stało na karcie albo w siatce; przy powtórce zasłoń listę i odtwórz układ; łącz słowo z krótkim obrazem sceny z książki.",
    "Wskazówki: policz sylaby i powiedz słowo w rytmie zdania; wracaj do słów o podobnej długości, bo łatwo je pomylić; nie ucz się samym wzrokiem, jeśli pomaga Ci powtarzalny wzór.",
    "Wskazówki: układaj wyrażenia z pomieszanych części; odtwarzaj kolejność trzech słów z paczki; po błędzie wykonaj to samo ćwiczenie jeszcze raz, zamiast tylko czytać poprawkę.",
    "Wskazówki: pytaj, kto w zdaniu mówi i czego chce; wybieraj słowo pasujące do sytuacji, nie tylko do słownika; po paczce streść scenę dwoma nowymi słowami.",
    "Wskazówki: nie spiesz się z kartą; po sprawdzianie oznacz słowa pewne i niepewne; wracaj najpierw do niepewnych; krótka sesja z pełną uwagą da więcej niż długa lista.",
    "Wskazówki: grupuj słowa z jednej sceny; szukaj, które słowo odstaje znaczeniem albo użyciem; porównuj bliskie znaczenia parami; wracaj do słów, które opisują rzeczy, miejsca i zmiany w świecie książki."
  };
  if (type < 0 || type >= MI_COUNT) return text[0];
  return text[type];
}

const char *profile_exercises(int type) {
  static const char *text[MI_COUNT] = {
    "W ćwiczeniach częściej wraca znaczenie, odwrotne pytanie, luka i zdanie z książki.",
    "W ćwiczeniach częściej wraca dopasowanie, układanie wyrażenia i luka.",
    "W ćwiczeniach częściej wraca siatka słów i dopasowanie.",
    "W ćwiczeniach częściej wraca rytm sylab i odtwarzanie kolejności. Bez dźwięku.",
    "W ćwiczeniach częściej wraca odtwarzanie kolejności i układanie wyrażenia.",
    "W ćwiczeniach częściej wraca zdanie z książki i wyrażenie w sytuacji.",
    "W ćwiczeniach częściej wraca odwrotne pytanie i spokojne nazwanie znaczenia.",
    "W ćwiczeniach częściej wraca dopasowanie i zdanie z książki."
  };
  if (type < 0 || type >= MI_COUNT) return text[0];
  return text[type];
}

const char *profile_disclaimer(void) {
  return "To tylko prosta ankieta i kilka krótkich zadań. Wynik jest sugestią, a nie zbadanym typem inteligencji. Patrz na niego jak na wskazówkę do ćwiczeń.";
}
