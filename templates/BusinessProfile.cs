using Abp.Domain.Entities.Auditing;
using Abp.Domain.Entities;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class BusinessProfile : FullAuditedEntity<Guid>, IMustHaveTenant
    {
        [MaxLength(100)]
        public string BusinessName { get; set; }
        [MaxLength(250)]
        public string Address { get; set; }
        [MaxLength(50)]
        public string BusinessEmail { get; set; }
        [MaxLength(15)]
        public string BusinessPhoneNo { get; set; }
        public int FirstMonthOfFiscalYear { get; set; }
        public Guid DefaultCurrencyId { get; set; }
        [MaxLength(20)]
        public string DefaultCurrencyName { get; set; }
        [MaxLength(10)]
        public string DefaultCurrencyCode { get; set; }
        [MaxLength(15)]
        public string SmsSenderAddress { get; set; }
        [MaxLength(350)]
        public string BusinessLogo { get; set; }
        public bool AgreedToTerms { get; set; }
        public bool SendSmsReceipt { get; set; }
        [MaxLength(50)]
        public string ApiKeySalt { get; set; } // as password
        
        [MaxLength(10)]
        public string AccountSecret { get; set; } // as username
        
        public Guid RhyoliteCbsClientId { get; set; }
        
        public Guid PayoutAccountId { get; set; }
        
        [MaxLength(50)]
        public string PayoutAccountNo { get; set; }
        public int TenantId { get; set; }
    }
}
