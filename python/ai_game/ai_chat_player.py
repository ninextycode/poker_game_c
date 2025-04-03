import game_model_py as gm
from ai_game.game_recorder import GameRecorder
from ai_game.openai_poker_chat import make_completion_request, get_assistant_message, system_prompts


class AIChatPlayer(gm.IPlayer):
    def __init__(self, name, chat_client, verbose=False, system_prompt=None):
        super().__init__()
        self.chat_client = chat_client
        self.recorder = GameRecorder(name)
        self.message_list = []
        self.hand = []
        self.community_cards = []
        self.name = name
        self.verbose = verbose
        
        self.system_prompt = system_prompt
        if system_prompt is None:
            self.system_prompt = str(system_prompts.default_system_prompt)

        self.reset()


    def reset(self):
        self.recorder = GameRecorder(self.name)
        self.message_list = [{"role": "system", "content": self.system_prompt}]
        self.hand = []
        self.community_cards = []


    def getName(self):
        return self.name
    

    def generate_bet_turn_prompt(self, player_stack, to_call, min_raise):
        game_events = self.recorder.hand_event_blocks[-1]
        community_cards_str = ""
        if len(self.community_cards) > 0:
            community_cards_str = "Community Cards: " + " ".join([str(card) for card in self.community_cards])

        prompt = "\n".join([
            "Game Events:",
            "\n".join(game_events),
            f"I'm {self.getName()}, I was dealt: " + " ".join([str(card) for card in self.hand]),
            community_cards_str,
            "What should I do?"
        ])

        return {
            "role": "user",
            "content": prompt
        }
        

    def onHandDealt(self, cards):
        self.hand = [gm.Card(cards[0]), gm.Card(cards[1])]
        self.recorder.onHandDealt(cards)


    def onBetTurn(self, total_stage_bet, to_call, min_raise, player_stack):
        self.recorder.onBetTurn(total_stage_bet, to_call, min_raise, player_stack)
                
        prompt = self.generate_bet_turn_prompt(player_stack, to_call, min_raise)

        completion = make_completion_request(self.chat_client, self.message_list + [prompt])
        message = completion.choices[0].message
        parsed = message.parsed
        
        if not parsed.success:
            raise RuntimeError(parsed.error_message)


        self.recorder.hand_events_block_ended() # should be called before any bet is made

        self.makeBetAttempt(parsed.bet_amount)

        self.message_list.append(prompt)
        self.message_list.append(get_assistant_message(message.content))

        if self.verbose:
            print()
            print(self.getName())
            for message in self.message_list:
                print(message['role'])
                print(message['content'])   
                print("-------------------------")
            print()

    
    def onIllegalBetOrder(self, expected_player):
        self.recorder.record_event(f"Illegal bet order, expected {expected_player}")
        raise RuntimeError(f"Illegal bet order. Expected: {expected_player}, got: {self.getName()}")
    

    def onIllegalBetValue(self, attempted_bet, total_stage_bet, to_call, min_raise, player_stack):
        # Print warning
        message_lines = [
            f"Warning: Illegal bet value {attempted_bet} from stack of {player_stack}. Correcting bet."
        ]
        
        # Correct the bet value
        if attempted_bet < to_call:
            # If attempted bet is less than minimum call, fold
            corrected_bet = min(to_call, player_stack)
            message_lines.append(f"Bet too low to call. Increasing to {corrected_bet}.")
        elif attempted_bet < to_call + min_raise and attempted_bet > to_call:
            # If attempted bet is more than call but less than minimum raise, call
            corrected_bet = min(to_call, player_stack)
            message_lines.append(f"Bet too low for a raise. Calling {corrected_bet}.")
        elif attempted_bet > player_stack:
            # If attempted bet is more than player stack, all-in
            corrected_bet = player_stack
            message_lines.append(f"Bet exceeds stack. Going all-in with {player_stack}.")
        else:
            # This should not happen but just in case
            corrected_bet = min(to_call, player_stack)
            message_lines.append(f"Unhandled case. Defaulting to call {corrected_bet}.")

        message_lines.append(
            f"{self.getName()}: Illegal bet value: {attempted_bet} " + 
            f"from stack of {player_stack}. Corrected to {corrected_bet}."
        )

        for l in message_lines: 
            self.recorder.record_event(l)
            
        print("\n".join(message_lines))

        # Make corrected bet
        self.makeBetAttempt(corrected_bet)


    def onBetAccepted(self, player_name, bet_type, current_bet, total_stage_bet, new_stack):
        self.recorder.onBetAccepted(player_name, bet_type, current_bet, total_stage_bet, new_stack)


    def onGameStart(self, player_names, player_stacks, small_blind, big_blind):
        self.recorder.onGameStart(player_names, player_stacks, small_blind, big_blind)

    def onGameEnd(self, player_names, player_stacks):
        self.recorder.onGameEnd(player_names, player_stacks)

    def onHandStart(self, player_names, player_stacks):
        self.reset()
        self.recorder.onHandStart(player_names, player_stacks)

    def onHandEnd(self, player_names, player_stacks, winning_pots):
        self.recorder.onHandEnd(player_names, player_stacks, winning_pots)

    def onPreflopStart(self):
        self.recorder.onPreflopStart()

    def onPreflopEnd(self, pots):
        self.recorder.onPreflopEnd(pots)

    def onFlopStart(self, card1, card2, card3):
        self.community_cards = [gm.Card(card1), gm.Card(card2), gm.Card(card3)]
        self.recorder.onFlopStart(card1, card2, card3)

    def onFlopEnd(self, pots):
        self.recorder.onFlopEnd(pots)

    def onTurnStart(self, card):
        self.community_cards.append(gm.Card(card))
        self.recorder.onTurnStart(card)

    def onTurnEnd(self, pots):
        self.recorder.onTurnEnd(pots)

    def onRiverStart(self, card):
        self.community_cards.append(gm.Card(card))
        self.recorder.onRiverStart(card)

    def onRiverEnd(self, pots):
        self.recorder.onRiverEnd(pots)

    def onShowdown(self, community_cards, player_names, player_hands):
        self.recorder.onShowdown(community_cards, player_names, player_hands)


