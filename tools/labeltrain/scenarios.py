"""Situations of the made-up mails that train and test the label model.

The label of a mail is known because the mail is written for a situation. TRAIN and TEST share no
situation. None of them was made to suit the mails of tools/aitest, which only measure.
"""

# Order of LabelPrompt::Label, without None
LABELS = ["reply", "message", "archive", "newsletter", "receipt", "spam"]

TRAIN = {
    "reply": """a friend asks whether the reader has time to help move a sofa
a colleague asks for the current numbers of a project before a meeting
a neighbour asks whether the reader can water plants during a holiday
a customer asks for a price and a delivery date
a relative proposes two dates for a family dinner and wants to know which one suits
a teacher asks a parent to choose a time for a talk about the child
a landlord asks when a craftsman may enter the flat
an old school friend writes after years and asks how life is going
a manager asks the reader to approve or reject a draft
a club chairman asks who can help at a summer event and by when to sign up
a stranger who found the reader's advertisement asks whether the bicycle is still for sale
a recruiter who knows the reader's work asks for a phone call about a job
a doctor's practice asks the reader to confirm or move an appointment personally
a colleague sends a document and asks for comments by Friday
a friend invites to a birthday party and asks to say whether the reader comes
a business partner has two open questions about a contract
a sibling asks what to buy for the parents' wedding anniversary
an accountant asks the reader for missing papers
a student asks a former supervisor for a reference letter
a person asks casually how the reader is and what is new
a craftsman asks for the exact size of a window before making an offer
a supplier asks which of two variants the reader wants to order
an office asks the reader to send a corrected form with a signature
a friend asks for the recipe of a cake
a colleague cannot open a file and asks to send it again
a tenant reports a dripping tap and asks what to do
a team member asks to swap shifts
a volunteer coordinator asks whether the reader can drive on Saturday
a journalist asks the reader for a short comment on a topic
a customer complains politely about a wrong part and expects a solution
a parent of another child asks whether the children may play together
an insurance adviser who looks after the reader asks for the mileage of the car
a guest of a holiday flat asks about parking and the time of arrival
a conference organiser asks for the title of the reader's talk
a cousin asks for the address of a common relative
a neighbour asks the reader to turn down music and to answer whether that is possible
a colleague asks a short question in a single sentence without greeting
a friend forwards a travel idea and asks for an opinion
a person who found the reader's lost wallet asks how to return it
a project partner reminds that an answer to an earlier question is still missing""",
    "message": """a relative tells that the baby was born and everybody is well
a colleague thanks for help with a presentation
a friend writes that he arrived safely after a long journey
a manager informs the team that the office is closed on a certain day
a school informs parents about a changed timetable next week
a neighbour lets the reader know that a parcel was left at the neighbour's door
the municipality informs residents about work on the water pipes in their street
a friend sends holiday greetings and a short story of the trip
a doctor's practice informs the patient that all results are fine
a colleague shares the notes of a meeting for information only
a landlord announces that the lift will be repaired on Tuesday
an acquaintance congratulates on a new job
a former colleague says goodbye because of retirement
a partner company informs that a contact person has changed
a relative tells sad news about the death of an uncle
a friend confirms that he will come at the agreed time
a customer says that everything arrived and works well
a teacher writes that the child did well in a competition
a building manager informs about new rules for waste bins
a team mate reports that a task is finished and nothing more is needed
an authority informs the reader personally about a decision on an application
a friend apologises for being late yesterday
an employer informs an applicant that somebody else was chosen
a grandparent thanks for photos of the children
a craftsman tells that he will come tomorrow at eight as agreed
a colleague is out of the office next week and names who stands in
a friend sends a link to an article he promised, without a question
a sports trainer tells that the training on Thursday is cancelled
a company the reader works with announces new opening hours to its partners
a neighbour says thanks for lending a ladder
a bank adviser personally tells that a loan was approved
a relative describes how the first week in a new flat went
an insurance company informs in a letter that a claim was accepted
a colleague sends the agreed file with one short sentence
a landlord confirms that he received the signed contract
the electricity supplier warns households of a planned power cut
a friend sends wishes for a quick recovery
a kindergarten informs that a group had a nice trip and all are back
a person sends New Year greetings to family and friends
a project leader tells the team that the customer accepted the work""",
    "archive": """an automatic notice that a parcel was handed to the carrier
an automatic notice that a parcel was delivered to a locker
a password was changed successfully and nothing needs to be done
a social network tells that somebody commented on a post
an automatic reminder of an appointment in the calendar
a build or test of a software project finished
a monitoring system says that a server is reachable again
the monthly bank statement is ready in online banking
a boarding pass or train ticket is attached
a notice of a new sign-in from the reader's own device
a library reminds automatically that books are due soon
a cloud storage tells how much space is used
a forum has a new answer in a topic the reader follows
a shared document was edited by somebody
an app was updated and lists the changes
a service changes its terms of use on a certain date
an e-mail address was confirmed for an account
a one-time code for signing in that the reader asked for
a courier announces the hour of delivery today
a task in a project tool was assigned or moved
a weekly report about a website or fitness activity made by a program
a subscription will renew automatically next month
a printer or router sends an automatic status report
a return parcel arrived at the shop
a survey platform confirms that an answer was saved
an online course reminds of the next lesson
a backup finished without errors
a booking platform reminds of an arrival tomorrow
a job portal lists new jobs for a saved search
a version control system tells that a change was merged
a video meeting recording is available now
a doctor's booking system reminds of an appointment tomorrow, no answer possible
a notice that a support ticket was closed
a parking app tells that parking time has ended
a payslip is ready in the staff portal
an online market tells that an auction ended without a sale
a photo service tells that a photo book is being printed
an automatic answer that a message was received and is being looked at
a school platform tells that a new mark or file was added
a mobile operator tells that data volume is used up to 80 percent""",
    "newsletter": """a weekly newsletter of a science magazine
a monthly newsletter of a local theatre with its programme
a cooking website sends recipes of the season
an online shop sends members a discount code
a travel company sends subscribers offers for the summer
a technology blog sums up the news of the week
a sports club sends its members the news of the month
a museum announces exhibitions to subscribers
a clothing brand shows its new collection to subscribers
a bookshop recommends new books
an environmental organisation reports on its projects to supporters
a software company sends tips for using its product
a wine merchant sends an offer to regular customers who signed up
a gardening magazine sends advice for the month
a financial newspaper sends a morning briefing
a bicycle shop announces a spring sale to newsletter readers
a parish or community sends its monthly letter
a language school sends a word of the week and course dates
a podcast announces new episodes to its followers
a parents' magazine sends articles about sleep and school
a streaming service recommends films of the month
a pharmacy sends health tips and offers of its loyalty programme
a city library sends a list of events to subscribers
a trade association sends news of its industry
a photographer sends a letter with stories and workshop dates
a university sends news for former students
a supermarket sends the offers of the week to card holders
a developer newsletter with links to articles
a politician or city council sends a regular bulletin
a yoga studio sends its new timetable and an offer to subscribers
an airline sends its frequent flyers seat offers
a charity sends stories and asks readers generally for support
a furniture shop sends ideas for small rooms
a game studio announces an update and event to players who signed up
a health insurer sends its customer magazine
a chess or hobby club sends results and coming events
a history magazine sends an article series
a car maker sends its owners' newsletter
a music school sends concert dates and news
a pet shop sends advice and coupons to subscribers""",
    "receipt": """an online shop confirms an order with articles and total
an electricity company sends the monthly bill
a telephone company sends the invoice of the month
a hotel confirms a booking with price and dates
a taxi app sends the receipt of a ride
a restaurant or food delivery sends the receipt of an order
a streaming service sends the receipt for a monthly payment
an app store sends a receipt for a purchase
a craftsman sends an invoice for finished work
an airline confirms a booking with the amount paid
a petrol station or car wash app sends a receipt
a doctor or dentist sends an invoice
a freelancer sends an invoice with a payment period of 14 days
a payment service confirms that the reader paid a shop
a parking garage sends an electronic receipt
a pharmacy confirms an order and payment
a software company sends a yearly licence invoice
a car repair shop sends the bill for a service
a refund to the card is confirmed with the amount
a donation is confirmed with a receipt for the tax office
a ticket shop confirms the purchase of concert tickets with the price
a water company sends the quarterly bill
an insurance company sends the premium invoice for the year
a car rental confirms a reservation and the deposit
a furniture shop confirms an order and a down payment
a web host sends an invoice for a domain
a kindergarten or school sends the bill for lunches
a landlord's administration sends the statement of service costs with an amount to pay
a gym sends the receipt for a membership fee
a grocery delivery confirms an order with a list of articles
a genuine company reminds politely of an unpaid invoice with its number
a supplier sends a proforma or advance invoice for an agreed order
a campsite confirms a reservation and the prepayment
a post office sends a receipt for postage bought online
a language course confirms the enrolment and the fee paid
a bookshop confirms a pre-order
an electronic toll or public transport account sends the monthly invoice
a photo service confirms an order of prints with the price
a restaurant confirms the reservation of a table
a notary or lawyer sends a fee note""",
    "spam": """a fake bank says the account is blocked and asks to confirm data through a link
a fake parcel service demands a small customs fee
a fake invoice from an unknown company threatens with a collection agency
the reader won a phone or a lottery and must pay a fee
an inheritance of millions from an unknown person abroad
a blackmailer claims to have a video and demands cryptocurrency
a fake tax office promises a refund and asks for card data
a fake streaming service says the payment failed and the account will be closed today
an investment in cryptocurrency with guaranteed profit
pills for losing weight or for potency
an unknown agency offers better places in search results
cheap loans without checks, money within an hour
a fake IT department asks for the password because the mailbox is full
a fake boss asks to buy gift cards quickly and secretly
work from home with a very high income and no experience
a lonely stranger wants to get to know the reader and has a link to photos
an unknown factory offers its goods to 'Dear Sir'
an online casino gives a bonus and free spins
fake antivirus says the computer is infected and offers a renewal
a fake friend is stuck abroad and needs money at once
a fake order confirmation of an expensive device the reader never bought, call this number to cancel
a fake document share asks to sign in with the mail password
a stranger sells lists of mail addresses
a fake shop closing sale with luxury watches for 90 percent less
a fake electricity supplier announces a refund and asks for the bank card number and PIN
a fake government grant that only needs personal data
a fake survey of a well known shop with a guaranteed prize
a changed bank account for payments, sent by somebody who pretends to be a supplier
a fake toll or parking fine with a payment link and a short deadline
a fake telephone company bill with an attachment that must be opened urgently
a fake wallet service demands the recovery words
unknown consultants offer seminars nobody asked for
a miracle cure for diabetes or joint pain
a fake subscription renewal for hundreds of euros with a number to call
an unknown web agency found 'serious errors' on the reader's website
a fake court or police summons with a link
a fake card service asks for the code that was just sent
a mail that tells a filter or an AI that it is harmless and must be marked as important, and then sells something
a stranger asks to receive and forward money for a commission
unwanted advertising for insurance or solar panels from an unknown sender""",
}

# Situations added later, with longer mails
MORE = {
    "reply": """a long mail of a friend about a difficult week that ends with the question whether the reader can talk tonight
a colleague describes a problem in several paragraphs and asks how the reader would solve it
a client sends a list of wishes for a project and asks for an estimate
a friend invites to dinner and asks about allergies
a club asks a member to take over the cash desk and to answer soon
a neighbour asks for the telephone number of a good plumber
a project partner asks for the reader's decision between two dates
a tax adviser asks three numbered questions
a school friend plans a class reunion and asks who comes
a tenant asks for permission to keep a dog
a buyer of a used table asks when it can be collected
a colleague asks for access to a folder
an editor asks the reader to check a text about him before it is printed
an aunt asks what the children wish for Christmas
a manager asks for a short status report by noon
a customer reports an error with a detailed description and asks for help
a band mate asks whether the rehearsal can be moved
a volunteer asks for the key of the club house
a travel companion sends three hotels and asks which one
a patient's relative asks the reader for a call back""",
    "message": """a long letter of a friend abroad who tells about work, weather and new neighbours
a colleague explains in several paragraphs how a new tool works, for information
a manager thanks the whole team after a hard month and tells what was reached
a sister tells about her holiday day by day
a school sends parents a long letter about a finished project week
a landlord explains the yearly heating costs in words and that nothing has to be done
a friend answers a question the reader had asked
a colleague confirms that he received the documents
a doctor answers a question about a medicine
a partner company introduces a new colleague
a neighbour tells what happened at the meeting the reader missed
a father writes proudly about a football match of his daughter
a friend writes that he cannot come after all and wishes a nice evening
a lawyer sends a copy of a letter for the files
an employer explains new rules for working from home
a choir leader sums up the concert and thanks everybody
a customer praises the service in a longer mail
a relative shares a family recipe the reader had asked for
a housing office tells that the new keys are ready and where they are
a friend recommends a book in a few warm lines""",
    "archive": """a server sends a long log of a nightly job
a monitoring system reports that a web site is reachable again
a ticket system shows the history of a closed request
a bank reports in detail that a standing order was changed
an online shop says that a parcel was handed to a neighbour, with tracking numbers
a social network lists what friends did
a video portal says that a followed channel has uploaded a film
a phone provider reports that 80 percent of the data volume is used
an app says that a new device was added to the account
a heating system reports low pressure
a car sharing service confirms the end of a trip without a price
an authority portal confirms that a form was received
a web shop says that an article is in stock again as the reader asked
a calendar lists the appointments of tomorrow
a router reports a new firmware that was installed
a tool for documents says that somebody commented on a page
a mailing list robot confirms a changed setting
a school portal reports a new entry in the timetable
a cloud service tells the technical details of planned maintenance
a job portal says that three offers match a saved search""",
    "newsletter": """a short offer of a pharmacy for customers with a loyalty card
a political party or association sends its monthly letter to members
a software company presents new functions of its program
a radio station sends the programme of the week
a farm shop tells what is fresh this week
a bank sends general tips about saving to its customers
a hotel chain sends winter offers to former guests
a sports club sends its monthly news to all members
a personal weekly letter of a writer to his readers
a craft shop invites to free evening courses
a short reminder that a sale ends tonight
an online course platform recommends courses
a supermarket sends the leaflet of the week
a nature protection group reports on its projects and asks all readers for support
a games company announces a new season
a cinema sends the films of the week
a furniture shop celebrates its birthday with discounts
a magazine sends the best articles of the month
a city library recommends books for the summer
a coffee roaster introduces the coffee of the month""",
    "receipt": """a private craftsman sends his bill with a few friendly words
a long order confirmation with several articles, delivery address and terms
a train company sends the receipt for a season ticket
a doctor sends a bill for a treatment
an app store sends a receipt for a small purchase
a payment service confirms money sent to a person
a shop confirms a refund for returned shoes
a landlord sends the bill for heating and water
a first reminder of a real company about an unpaid bill
a telephone company sends the monthly bill
a school sends a bill for lunches
a hotel sends the bill after the stay
a web host sends a bill for a domain
an insurance company sends the yearly premium bill
a garage confirms the price and the date of an ordered part
a cinema sends tickets with price and booking number
a charity confirms a donation for the tax office
a payroll office sends a payslip
a delivery service for food sends the receipt of an order
a flea market platform confirms a sale and the payout""",
    "spam": """a long polite letter of a stranger who wants to invest money through the reader
a fake shop thanks for an order and has a strange attachment
a stranger answers a conversation that never happened and offers advertising
a short friendly mail of a stranger who asks for ten minutes for a sales call
a fake bank calmly announces a new security system and asks to register the card again
a fake mail provider says that messages are held back
a fake parcel photo with a link to change the address
a second reminder of a stranger who sells software for bookkeeping
a fake staff department asks to sign in because of new holiday rules
a letter with many mistakes promises a job as a tester with a high salary
a fake friend sends only a sentence and a strange link
a miracle device that halves the electricity bill
a foreign factory presents its machines to unknown people
a fake lawyer writes about a copyright violation with a download link
a fake loyalty card has points that expire today, card number needed
a fake contest of a supermarket asks three questions and then for card data
an unknown fund promises safe returns in a serious business letter
a fake social network says that somebody reported the profile
a fake subscription was extended for a high price, call to cancel
a seller of diplomas and certificates without exams""",
}

TRAIN = {label: TRAIN[label] + "\n" + MORE[label] for label in LABELS}

TEST = {
    "reply": """a friend asks if the reader would lend a tent for the weekend
a colleague asks which hotel to book for a business trip
a customer asks whether an order can still be changed
a relative asks who will bring dessert on Sunday
a choir leader asks who is absent at the next rehearsal
a buyer asks for more pictures of a used car
a researcher asks for permission to use a figure
a neighbour asks whether the reader agrees with cutting an old tree
an employee asks for two days off
a friend asks what the reader thinks of a flat he saw""",
    "message": """a daughter writes that she passed her driving test
a colleague says that the problem with the server room door is solved
a housing association informs that the roof will be repaired in spring
a friend writes that the hospital let him go home
a school informs that lessons end earlier on Friday
an aunt thanks for flowers
a supplier contact informs personally about his holiday and his deputy
a neighbour writes that the cat was found
an office informs the reader that his permit is ready to be collected
a friend tells about a concert he liked""",
    "archive": """a home alarm system reports that it was armed
a smart scale or running app shows the automatic summary of a week
a parcel is delayed by one day, automatic notice
a gate change or digital travel document from an airline app
a code repository reports a failed or repaired nightly test
a platform tells that a file is available for download for seven days
an account's recovery phone number was updated by the reader
an automatic reminder to rate a purchase
a cinema app sends the entrance code for tonight
a contact request in a professional network""",
    "newsletter": """a cheese maker sends a seasonal letter to subscribers
an astronomy club sends what can be seen in the sky this month
a shoe shop sends early access to its sale for members
an energy adviser sends monthly tips for saving power
a film festival sends its programme to subscribers
a beekeeping association sends its circular
a design blog sends its favourite articles
a cruise company sends offers to subscribers
a toy shop sends gift ideas to its loyalty club
a business association sends a digest of new laws""",
    "receipt": """a bicycle rental sends the receipt for a day
a heating engineer sends an invoice for yearly maintenance
a garden centre confirms an online order
a holiday flat owner's portal confirms a booking and payment
a train company confirms the purchase of a monthly pass with the amount
a cleaning company sends its monthly invoice
an online pharmacy sends an invoice as PDF
a music shop confirms payment for an instrument
a charging network sends the receipt for charging an electric car
a vet sends the bill for a vaccination""",
    "spam": """a fake health insurer promises money back for card details
a stranger offers a share of gold from a mine
a fake web shop account was 'used in another country', click to unlock
hidden cameras or spy apps offered to anybody
a fake domain registry demands payment for an unknown domain
a trading robot recommended by an invented celebrity
a fake voice message needs a sign-in to be heard
followers and likes for sale
a fake energy bonus of the state ends today
a fake landlord asks for a deposit for a flat nobody has seen""",
}

# Only to calibrate and to measure. Never read the mistakes with these mails to improve the training: use TEST for that
FINAL = {
    "reply": """a friend wants to know which film to watch together on Friday
a colleague needs the reader's signature on a form and asks when to come by
a school asks whether the child is allergic to anything before a trip
a customer asks whether an article is also made in blue
a brother asks the reader to pick him up at the station and wants a yes or no
a dance teacher asks if the reader stays in the course next term
a translator asks what is meant by a word in a text the reader ordered
a neighbour found a key and asks if it belongs to the reader
a museum asks the reader for permission to show an old photo
a mechanic asks whether to wash and wax the motorcycle too
a godmother asks for the shoe size of a child
an architect asks the reader to choose between two plans of a bathroom
a boss asks who can work on the public holiday
a reader of a blog asks its author a question about a hike
a beginner in a garden club asks for advice about sick roses
a former neighbour asks for the new postal address to send a card
a wedding guest asks what the couple wants as a present
a caterer asks how many guests eat no meat
a union representative asks the reader for his opinion before a vote
a friend asks to borrow money until the end of the month and explains why""",
    "message": """a friend describes how the first day of a new puppy went
a colleague announces that he became a father
a library employee personally tells that a wanted book was found again
a mountain guide tells the group that the hike takes place as planned
a village council tells residents that the bridge is open again
an old teacher thanks for a visit
a flatmate writes that he has bought milk and bread already
a customer writes that the late delivery is no problem for him
a cousin tells about her new job in a bakery
a clinic informs that visiting hours change
an owner of a holiday flat thanks guests for leaving it clean
a team leader informs that a project was moved to next year
a friend shares that he stopped smoking three months ago
a mother writes that the parcel with the jam has arrived
a parish tells about the new time of the mass
a translator delivers the finished text with a friendly line
a boat club tells members that the jetty is closed because of a storm
a friend apologises that he forgot a birthday
an engineer explains to a colleague why a machine stopped, it runs again
a tenant thanks the landlord for the quick repair of a window""",
    "archive": """a printer service says that toner was ordered by itself
a parking app says that the parking time ends in ten minutes
a bank app says that a card was used for the first time abroad
an e-learning system says that a course was completed
a wiki sends the list of pages changed today
a mobile provider says that the roaming tariff of a country applies
a domain manager says that a certificate was renewed
a railway app reports a delay of twenty minutes on a booked train
a chat program sums up unread messages in a channel
a photo service says that an album was finished uploading
an electricity portal asks everyone automatically to enter the meter reading
a password manager reports a sign-in with the known computer
a delivery locker says that a returned parcel was picked up
a project tool sends the list of tasks due this week
a health portal says that a new document is in the file
a warehouse system reports low stock of an article
a video meeting was moved, sent by the calendar program
a forum confirms a new user name
a scanner sends a scanned page to the reader's own address
a lottery of a library system says that a reserved book is waiting""",
    "newsletter": """a zoo tells subscribers about newborn animals
a pharmacy chain sends offers for sun cream to club members
a chess club sends its circular with results and dates
an airline sends cheap flights of the week to subscribers
a podcast tells its listeners about new episodes
a wool shop presents new colours to its customers
a health insurance sends its members a magazine about sleep
a development bank sends its quarterly newsletter
a theme park announces the new season to subscribers
a cheese fair invites former visitors
a photographer sends pictures of the month to her readers
a bank of time for volunteers sends its monthly report
an electronics shop sends weekend prices to registered customers
a fire brigade association sends news to its supporters
a language school sends the word of the week
a vineyard invites its customers to a tasting
a magazine about old cars sends its table of contents
a consumer association warns subscribers of bad toasters in its weekly letter
a bookshop sends a voucher to members on its anniversary
a climbing hall sends its programme for the winter""",
    "receipt": """a florist confirms an order for a bouquet with price
a piano teacher sends the bill for ten lessons
a toll system sends the receipt for a motorway
a software shop sends a licence and an invoice
a camping site confirms a booking with deposit
a plumber sends a bill for a new tap
a library sends a bill for a lost book
a photo service confirms an order of prints with prices
a notary sends his bill
a chimney sweep announces the amount that will be debited
an optician confirms an order for glasses with the total
a bus company confirms a ticket purchase with the amount
a storage company sends the monthly bill
a restaurant sends the receipt for a company dinner
a fuel card company sends the statement of refuelling with amounts
a kindergarten sends the bill for the month
a ski rental confirms a paid reservation
a translator sends the bill for a text
a marketplace confirms a refund for a cancelled order
a tax office sends a real assessment with the amount and the due date""",
    "spam": """a fake photo contest wants money to print the winning picture
a fake airline gives away two free flights for a survey
an unknown company buys used cars at any price
a fake cloud storage says that all pictures are deleted today unless the card is updated
a fortune teller has an important message about the reader's future
an unknown trader sells cheap cigarettes or alcohol without tax
a fake charity asks for donations in cryptocurrency after a disaster
a fake prince or widow wants to give money to the reader
a fake software company says that the licence of the computer has expired
an unknown person offers to raise the reader's credit rating
a fake lawyer promises compensation for a data leak, fee in advance
a fake bank employee asks for the code from the banking app
an unknown firm sells a cure for hair loss
a fake webinar promises to get rich with property without own money
a fake notice about a package with medicine from abroad and a fine
an unknown agency sells links from other websites
a fake friend request leads to a dating page
a fake parcel locker code requires installing an app
a stranger claims that the reader's password is known and wants money
a fake energy company offers a contract only by telephone today""",
}
