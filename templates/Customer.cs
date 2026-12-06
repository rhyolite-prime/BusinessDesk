using Abp.Domain.Entities.Auditing;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;

namespace RhyolitePos.Models
{
    public class Customer : FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
        [MaxLength(65)]
        public string Username { get; set; }    
    
        [MaxLength(65)]
        public string FirstName { get; set; }
    
        [MaxLength(65)]
        public string LastName { get; set; }
        
        [MaxLength(15)]
        public string PhoneNumber { get; set; }
        [MaxLength(50)]
        public string Email { get; set; }
        public Guid RankId { get; set; }
        [MaxLength(50)]
        public string RankName { get; set; }
        public decimal TotalAmountSpent { get; set; }
        public int NumberOfVisits { get; set; }
        public int LoyaltyPoints { get; set; }
        [MaxLength(60)]
        public string DefaultRegion { get; set; }
        
        //credit profile settings
        public decimal CreditLimit { get; set; }
        public decimal CurrentBalance { get; set; }
        public int DefaultCreditTermInDays { get; set; }
        public bool IsCreditAllowed { get; set; }
        public bool BlockedFromCredit { get; set; }
        [MaxLength(150)]
        public string Notes { get; set; }
        public int TenantId { get; set; }
    }
}
