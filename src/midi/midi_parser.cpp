/*
  Taken from https://github.com/electro-smith/libDaisy
*/

#include "audio_toolbox/midi/midi_parser.hpp"

using namespace audio_toolbox;

namespace
{
/** @brief True for the messages that carry a single data byte. */
bool has_one_data_byte(const MidiToken& message)
{
    return message.type == MidiStatusType::ChannelPressure || message.type == MidiStatusType::ProgramChange ||
           (message.type == MidiStatusType::SystemCommon &&
            (message.sc_type == SystemCommonType::MTCQuarterFrame || message.sc_type == SystemCommonType::SongSelect));
}
} // namespace

bool MidiParser::parse(uint8_t byte, MidiToken* event_out)
{
    // System real-time bytes may appear anywhere, even inside another message: emit them on their own and leave the
    // state of the message in progress untouched.
    if ((byte & SYSTEM_REAL_TIME_STATUS_MASK) == SYSTEM_REAL_TIME_STATUS_MASK)
    {
        if (event_out != nullptr)
        {
            MidiToken real_time{};
            real_time.type = MidiStatusType::SystemRealTime;
            real_time.channel = 0;
            real_time.sc_type = SystemCommonType::SystemCommonLast;
            real_time.srt_type = static_cast<SystemRealTimeType>(byte & SYSTEM_REAL_TIME_MASK);
            *event_out = real_time;
        }
        return true;
    }

    // reset parser when status byte is received
    bool did_parse = false;

    if ((byte & STATUS_BYTE_MASK) && pstate_ != ParserSysEx)
    {
        pstate_ = ParserEmpty;
    }
    switch (pstate_)
    {
        case ParserEmpty:
            // check byte for valid Status Byte
            if (byte & STATUS_BYTE_MASK)
            {
                // Get MessageType, and Channel
                incoming_message_.channel = byte & CHANNEL_MASK;
                incoming_message_.type = static_cast<MidiStatusType>((byte & MESSAGE_MASK) >> 4);
                incoming_message_.sc_type = SystemCommonType::SystemCommonLast;

                // Validate, and move on.
                if (incoming_message_.type < MidiStatusType::MessageLast)
                {
                    pstate_ = ParserHasStatus;

                    if (incoming_message_.type == MidiStatusType::SystemCommon)
                    {
                        // System common messages cancel running status
                        running_status_ = MidiStatusType::MessageLast;
                        incoming_message_.channel = 0;
                        incoming_message_.sc_type = static_cast<SystemCommonType>(byte & 0x07);
                        // sysex
                        if (incoming_message_.sc_type == SystemCommonType::SystemExclusive)
                        {
                            pstate_ = ParserSysEx;
                            incoming_message_.sysex_message_len = 0;
                        }
                        // short circuit
                        else if (incoming_message_.sc_type > SystemCommonType::SongSelect)
                        {
                            pstate_ = ParserEmpty;
                            if (event_out != nullptr)
                            {
                                *event_out = incoming_message_;
                            }
                            did_parse = true;
                        }
                    }
                    else // Channel Voice or Channel Mode
                    {
                        running_status_ = incoming_message_.type;
                    }
                }
                // Else we'll keep waiting for a valid incoming status byte
            }
            else if (running_status_ != MidiStatusType::MessageLast)
            {
                // Handle as running status
                incoming_message_.type = running_status_;
                incoming_message_.data[0] = byte & DATA_BYTE_MASK;
                // check for single byte running status
                if (has_one_data_byte(incoming_message_))
                {
                    // Send the single byte update
                    pstate_ = ParserEmpty;
                    if (event_out != nullptr)
                    {
                        *event_out = incoming_message_;
                    }
                    did_parse = true;
                }
                else
                {
                    pstate_ = ParserHasData0; // we need to get the 2nd byte yet.
                }
            }
            // Else it is a data byte without running status: ignore it
            break;
        case ParserHasStatus:
            if ((byte & STATUS_BYTE_MASK) == 0)
            {
                incoming_message_.data[0] = byte & DATA_BYTE_MASK;
                if (has_one_data_byte(incoming_message_))
                {
                    // these are just one data byte, so we short circuit back to
                    // start
                    pstate_ = ParserEmpty;
                    if (event_out != nullptr)
                    {
                        *event_out = incoming_message_;
                    }
                    did_parse = true;
                }
                else
                {
                    pstate_ = ParserHasData0;
                }

                // ChannelModeMessages (reserved Control Changes)
                if (running_status_ == MidiStatusType::ControlChange && incoming_message_.data[0] > 119)
                {
                    incoming_message_.type = MidiStatusType::ChannelMode;
                    running_status_ = MidiStatusType::ChannelMode;
                    incoming_message_.cm_type = static_cast<ChannelModeType>(incoming_message_.data[0] - 120);
                }
            }
            else
            {
                // invalid message go back to start ;p
                pstate_ = ParserEmpty;
            }
            break;
        case ParserHasData0:
            if ((byte & STATUS_BYTE_MASK) == 0)
            {
                incoming_message_.data[1] = byte & DATA_BYTE_MASK;

                // velocity 0 NoteOns are NoteOffs
                if (running_status_ == MidiStatusType::NoteOn && incoming_message_.data[1] == 0)
                {
                    incoming_message_.type = MidiStatusType::NoteOff;
                }

                // At this point the message is valid, and we can complete this
                // MidiToken
                if (event_out != nullptr)
                {
                    *event_out = incoming_message_;
                }
                did_parse = true;
            }
            else
            {
                // invalid message go back to start ;p
                pstate_ = ParserEmpty;
            }
            // Regardless, of whether the data was valid or not we go back to
            // empty because either the message is queued for handling or its
            // not.
            pstate_ = ParserEmpty;
            break;
        case ParserSysEx:
            // end of sysex
            if (byte == 0xf7)
            {
                pstate_ = ParserEmpty;
                if (event_out != nullptr)
                {
                    *event_out = incoming_message_;
                }
                did_parse = true;
            }
            else if (incoming_message_.sysex_message_len < SYSEX_BUFFER_LEN)
            {
                incoming_message_.sysex_data[incoming_message_.sysex_message_len] = byte;
                incoming_message_.sysex_message_len++;
            }
            break;
        default:
            break;
    }

    return did_parse;
}

void MidiParser::reset()
{
    pstate_ = ParserEmpty;
    incoming_message_ = MidiToken{};
    incoming_message_.type = MidiStatusType::MessageLast;
    incoming_message_.sc_type = SystemCommonType::SystemCommonLast;
    running_status_ = MidiStatusType::MessageLast;
}
