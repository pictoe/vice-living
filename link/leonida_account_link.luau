-- [vice-living-link 1] Leonida Account <-> other mods (Vice Living first), over vise.events. Inserted into
-- leonida_account.luau just before its vise.on_tick by Vice Living's installer (and offered upstream as a pull request).
-- Event handlers may not call natives or write the save, and a second vise.on_tick would replace the bank's own, so
-- requests are queued here and handled from the bank's tick (linkTick(), called after menuTick()).
--
-- Protocol 1, every field flat:
--   <- leonida_account.hello    { v = 1, from = "..." }                     answered with leonida_account.ready
--   <- leonida_account.request  { v = 1, id = N, op = "balance"|"take"|"add", amount = N, note = "...", from = "..." }
--   -> leonida_account.ready    { v = 1, who = "Jason", balance = N }
--   -> leonida_account.reply    { v = 1, id = N, ok = bool, who = "Jason", amount = N, balance = N, error = "..." }
-- "take" is all or nothing. The account is the one of the character being played. Money in the game (cash, BuckMe)
-- is moved by the other mod, never here.
local linkQueue: { any } = {}
vise.events.on("leonida_account.hello", function(p: any)
    if #linkQueue < 32 then table.insert(linkQueue, { hello = true }) end
end)
vise.events.on("leonida_account.request", function(p: any)
    if type(p) == "table" and #linkQueue < 32 then table.insert(linkQueue, p) end
end)

local function linkTick()
    if #linkQueue == 0 then return end
    local q = linkQueue
    linkQueue = {}
    local who = if ready then whoAmI() else nil
    local name = if who then NAMES[who] else nil
    local have = if name then accounts[who] or 0 else 0
    for _, p in q do
        if p.hello then
            if name then vise.events.emit("leonida_account.ready", { v = 1, who = name, balance = have }) end
        else
            local id, op = tonumber(p.id) or 0, tostring(p.op or "")
            local amount = math.floor(tonumber(p.amount) or 0)
            local function answer(ok: boolean, err: string?)
                vise.events.emit("leonida_account.reply", { v = 1, id = id, ok = ok, who = name or "", amount = if ok then amount else 0,
                    balance = if name then accounts[who] or 0 else 0, error = err or "" })
            end
            if not name then
                answer(false, if ready then "This character has no account." else "The bank is unavailable right now.")
            elseif op == "balance" then
                amount = 0
                answer(true)
            elseif amount <= 0 then
                answer(false, "No amount.")
            elseif op == "take" then
                if have < amount then
                    answer(false, "Not enough in your account (" .. money(have) .. ").")
                else
                    accounts[who] = have - amount
                    if save() then
                        have = accounts[who]
                        addHistory(who, "P", amount)
                        answer(true)
                    else
                        accounts[who] = have
                        answer(false, "Couldn't write to your save. Nothing moved.")
                    end
                end
            elseif op == "add" then
                -- the other mod has already let go of this money: kept even when the save fails now (saveOrRetry)
                accounts[who] = have + amount
                have = accounts[who]
                addHistory(who, "I", amount)
                answer(true)
            else
                answer(false, "Unknown request.")
            end
        end
    end
end
-- [/vice-living-link]
